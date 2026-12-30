/*
 *  solaris-web — Solaris in a browser on this machine, the SAME UI as the window (R-WEB-1).
 *
 *  The user (2026-12-05): "make solaris run on web at local host with the same ui as desktop version". So this is not a
 *  second UI: it runs THE app — the same App, the same SolarisService and the same machine host as `solaris` (linux_main),
 *  its codecs, its sound devices, its plugins — and only swaps the window for a page:
 *
 *      the frames   the App renders into a Cairo image surface exactly as the GTK window's does (the same CairoTarget,
 *                   the same embedded fonts), at the page's size × its devicePixelRatio; the tiles that changed since
 *                   the last frame are sent to the page over a WebSocket, which puts them on a canvas
 *      the input    the page sends the pointer, the wheel, the keys (as X keysyms, what the window's KeyInput reads) and
 *                   what a key types; they reach App::pointer / wheel / key as the window's do
 *      the rest     the cursor and the title follow the App's; Copy reaches the page's clipboard; a file to open or save
 *                   is asked on the page (a path on this machine)
 *      the sound    the machine's own (PulseAudio / PipeWire): the page is on this machine
 *
 *      solaris-web [--port 8796] [--bind 127.0.0.1] [song.slp]      then open http://127.0.0.1:8796/
 *
 *  One page drives it at a time: a new page takes over (the old one is told and closed). Bound to 127.0.0.1 unless told
 *  otherwise — whoever reaches the port drives Solaris, its files and its sound.
 */
#include "App.h"
#include "EmbeddedFonts.h"
#include "KeyInput.h"
#include "Cursor.h"
#include "ServiceHost.h"
#include "SolarisService.h"
#include "../../core/Artboard/src/adapter/native/CairoTarget.h"
#include <arpa/inet.h>
#include <cairo.h>
#include <glib.h>
#include <zlib.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#include <fcntl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace arstro;
using arstro::solaris_ui::App;
using arstro::solaris_ui::AppHooks;

namespace
{
    constexpr int kTile = 64;
    constexpr size_t kBacklog = 24u << 20; // a page this far behind gets no new frame until it catches up
    constexpr int kInFlight = 2;           // frames on the way before the page says it drew one: a slow link never drowns

    double nowMs()
    {
        static const auto t0 = std::chrono::steady_clock::now();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    }

    // ── a tiny JSON reader for the page's messages: flat objects of numbers, booleans and strings ──
    struct Msg
    {
        std::map<std::string, std::string> s;
        std::map<std::string, double> n;
        std::string str(const char *k) const { auto it = s.find(k); return it == s.end() ? std::string() : it->second; }
        double num(const char *k, double d = 0.0) const { auto it = n.find(k); return it == n.end() ? d : it->second; }
        bool flag(const char *k) const { return num(k) != 0.0; }
    };
    bool parseMsg(const std::string &j, Msg &m)
    {
        size_t i = j.find('{');
        if (i == std::string::npos) return false;
        ++i;
        auto ws = [&] { while (i < j.size() && (j[i] == ' ' || j[i] == '\n' || j[i] == '\t' || j[i] == '\r' || j[i] == ',')) ++i; };
        auto str = [&](std::string &out) -> bool {
            if (j[i] != '"') return false;
            ++i;
            while (i < j.size() && j[i] != '"')
            {
                if (j[i] == '\\' && i + 1 < j.size())
                {
                    const char c = j[++i];
                    if (c == 'n') out += '\n';
                    else if (c == 't') out += '\t';
                    else if (c == 'u' && i + 4 < j.size())
                    {
                        const unsigned cp = (unsigned)std::stoul(j.substr(i + 1, 4), nullptr, 16);
                        char buf[8] = {0};
                        g_unichar_to_utf8((gunichar)cp, buf);
                        out += buf;
                        i += 4;
                    }
                    else out += c;
                }
                else out += j[i];
                ++i;
            }
            ++i;
            return true;
        };
        while (true)
        {
            ws();
            if (i >= j.size() || j[i] == '}') return true;
            std::string key;
            if (!str(key)) return false;
            ws();
            if (j[i] != ':') return false;
            ++i;
            ws();
            if (j[i] == '"') { std::string v; str(v); m.s[key] = v; }
            else if (j.compare(i, 4, "true") == 0) { m.n[key] = 1.0; i += 4; }
            else if (j.compare(i, 5, "false") == 0) { m.n[key] = 0.0; i += 5; }
            else if (j.compare(i, 4, "null") == 0) { i += 4; }
            else
            {
                size_t e = i;
                while (e < j.size() && (std::isdigit((unsigned char)j[e]) || j[e] == '-' || j[e] == '.' || j[e] == 'e' || j[e] == 'E' || j[e] == '+')) ++e;
                m.n[key] = std::atof(j.substr(i, e - i).c_str());
                i = e;
            }
        }
    }
    std::string jsonString(const std::string &s)
    {
        std::string o = "\"";
        for (unsigned char c : s)
        {
            if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
            else if (c == '\n') o += "\\n";
            else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
            else o += (char)c;
        }
        return o + "\"";
    }

    // ── a connection: an HTTP request, then (upgraded) a WebSocket ──
    struct Conn
    {
        int fd = -1;
        std::string in, out;
        bool ws = false, closing = false;
    };

    std::string wsFrame(int opcode, const std::string &payload)
    {
        std::string f;
        f += (char)(0x80 | opcode);
        const size_t n = payload.size();
        if (n < 126) f += (char)n;
        else if (n < 65536) { f += (char)126; f += (char)(n >> 8); f += (char)(n & 0xff); }
        else
        {
            f += (char)127;
            for (int k = 7; k >= 0; --k) f += (char)((uint64_t)n >> (8 * k) & 0xff);
        }
        return f + payload;
    }

    struct Web
    {
        // the same machine host as the window
        solaris::SolarisService svc{solaris_host::desktopServiceHost()};
        std::unique_ptr<App> app;
        artboard::CairoTarget target;
        int listenFd = -1;
        std::vector<Conn> conns;
        int page = -1;            // the fd of the page that drives, −1 none
        int inFlight = 0;         // frames sent the page has not said it drew: at most kInFlight (flow control)
        std::string webDir;
        // the frame
        int cssW = 1440, cssH = 900;
        double dpr = 1.0, surfDpr = 0.0;
        cairo_surface_t *surf = nullptr;
        cairo_t *cr = nullptr;
        int pxW = 0, pxH = 0;
        std::vector<uint32_t> last; // what the page holds
        bool full = true, dirty = true;
        double lastFrameMs = -1e9;
        std::string title, cursor;
        std::function<void(const std::string &)> pickDone;

        ~Web()
        {
            if (cr) cairo_destroy(cr);
            if (surf) cairo_surface_destroy(surf);
        }

        void send(int fd, const std::string &bytes)
        {
            for (auto &c : conns)
                if (c.fd == fd) c.out += bytes;
        }
        void sendText(const std::string &json)
        {
            if (page >= 0) send(page, wsFrame(1, json));
        }
        size_t backlog() const
        {
            for (const auto &c : conns)
                if (c.fd == page) return c.out.size();
            return 0;
        }

        void resize(int w, int h, double ratio)
        {
            cssW = std::max(320, w);
            cssH = std::max(240, h);
            dpr = std::clamp(ratio, 1.0, 3.0);
            const int pw = (int)std::lround(cssW * dpr), ph = (int)std::lround(cssH * dpr);
            if (pw != pxW || ph != pxH || std::fabs(dpr - surfDpr) > 1e-9)
            {
                surfDpr = dpr;
                if (cr) cairo_destroy(cr);
                if (surf) cairo_surface_destroy(surf);
                surf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, pw, ph);
                // the page's scale under every transform the app sets (CairoTarget::setTransform replaces the matrix, so a
                // cairo_scale would be lost) — as GTK does for a HiDPI window
                cairo_surface_set_device_scale(surf, dpr, dpr);
                cr = cairo_create(surf);
                pxW = pw;
                pxH = ph;
                last.assign((size_t)pw * ph, 0xFFFFFFFFu);
            }
            app->setSize(cssW, cssH);
            full = dirty = true;
        }

        // ── one frame: rendered as the window renders, the changed tiles sent ──
        void frame()
        {
            if (page < 0 || !surf) return;
            cairo_save(cr);
            cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
            cairo_set_source_rgb(cr, 0, 0, 0);
            cairo_paint(cr);
            cairo_restore(cr);
            cairo_save(cr);
            target.setContext(cr);
            app->render(target, nowMs());
            cairo_restore(cr);
            cairo_surface_flush(surf);
            const unsigned char *d = cairo_image_surface_get_data(surf);
            const int stride = cairo_image_surface_get_stride(surf);
            // the message: "SFRM", W, H, the tile count, then each tile: x, y, w, h and its RGBA
            std::string msg = "SFRM";
            auto u16 = [&](int v) { msg += (char)(v & 0xff); msg += (char)((v >> 8) & 0xff); };
            u16(pxW);
            u16(pxH);
            const size_t countAt = msg.size();
            u16(0);
            int tiles = 0;
            for (int ty = 0; ty < pxH; ty += kTile)
                for (int tx = 0; tx < pxW; tx += kTile)
                {
                    const int tw = std::min(kTile, pxW - tx), th = std::min(kTile, pxH - ty);
                    bool changed = full;
                    for (int y = 0; y < th && !changed; ++y)
                        changed = std::memcmp(d + (size_t)(ty + y) * stride + (size_t)tx * 4, &last[(size_t)(ty + y) * pxW + tx], (size_t)tw * 4) != 0;
                    if (!changed) continue;
                    ++tiles;
                    u16(tx); u16(ty); u16(tw); u16(th);
                    const size_t at = msg.size();
                    msg.resize(at + (size_t)tw * th * 4);
                    unsigned char *o = (unsigned char *)&msg[at];
                    for (int y = 0; y < th; ++y)
                    {
                        const uint32_t *row = (const uint32_t *)(d + (size_t)(ty + y) * stride) + tx;
                        std::memcpy(&last[(size_t)(ty + y) * pxW + tx], row, (size_t)tw * 4);
                        for (int x = 0; x < tw; ++x)
                        {
                            const uint32_t p = row[x]; // Cairo's RGB24: 0x00RRGGBB
                            *o++ = (unsigned char)(p >> 16);
                            *o++ = (unsigned char)(p >> 8);
                            *o++ = (unsigned char)p;
                            *o++ = 255;
                        }
                    }
                }
            msg[countAt] = (char)(tiles & 0xff);
            msg[countAt + 1] = (char)((tiles >> 8) & 0xff);
            full = false;
            dirty = false;
            if (tiles > 0)
            {
                // deflated (zlib, fastest): a UI frame shrinks ~10–30×, so a forwarded port or a HiDPI page keeps up; the page
                // inflates it with DecompressionStream. "SFRZ" + the raw size + the deflated bytes.
                uLongf zn = compressBound((uLong)msg.size());
                std::string z(8 + zn, '\0');
                std::memcpy(&z[0], "SFRZ", 4);
                const uint32_t raw = (uint32_t)msg.size();
                std::memcpy(&z[4], &raw, 4);
                if (compress2((Bytef *)&z[8], &zn, (const Bytef *)msg.data(), (uLong)msg.size(), 1) == Z_OK)
                {
                    z.resize(8 + zn);
                    send(page, wsFrame(2, z));
                }
                else send(page, wsFrame(2, msg));
                ++inFlight;
            }
            // the cursor and the title, when they change
            const std::string cur = arstro::solaris_ui::cursorName(app->cursor());
            if (cur != cursor) { cursor = cur; sendText("{\"t\":\"cursor\",\"name\":" + jsonString(cur) + "}"); }
            if (const std::string tl = app->windowTitle(); tl != title) { title = tl; sendText("{\"t\":\"title\",\"text\":" + jsonString(tl) + "}"); }
        }

        // ── the page's input ──
        void onMessage(const std::string &text)
        {
            Msg m;
            if (!parseMsg(text, m)) return;
            const std::string t = m.str("t");
            const double now = nowMs();
            if (t == "size")
            {
                resize((int)m.num("w"), (int)m.num("h"), m.num("dpr", 1.0));
                std::printf("solaris-web: the page is %d × %d at ×%.2f (%d × %d pixels)\n", cssW, cssH, dpr, pxW, pxH);
                std::fflush(stdout);
            }
            else if (t == "p")
                app->pointer((int)m.num("k"), m.num("x"), m.num("y"), (int)m.num("b"), now, m.flag("alt"), m.flag("shift"), m.flag("ctrl"));
            else if (t == "w") app->wheel(m.num("x"), m.num("y"), m.num("dy"), m.flag("ctrl"), m.flag("side"), m.flag("alt"));
            else if (t == "k")
            {
                artboard::KeyEvent ke;
                ke.type = artboard::KeyEvent::Type::Down;
                ke.shift = m.flag("shift");
                ke.ctrl = m.flag("ctrl");
                ke.alt = m.flag("alt");
                ke.keyCode = arstro::solaris_ui::keyCodeOfKeysym((uint32_t)m.num("sym"));
                if (ke.keyCode) app->key(ke);
                const std::string typed = m.str("text"); // what the press types, as the window's onKey sends it
                if (!typed.empty())
                {
                    const gunichar u = g_utf8_get_char(typed.c_str());
                    if (arstro::solaris_ui::keyTypes(u, ke.ctrl, ke.alt))
                    {
                        artboard::KeyEvent tx;
                        tx.type = artboard::KeyEvent::Type::Text;
                        tx.text = typed;
                        app->key(tx);
                    }
                }
            }
            else if (t == "picked")
            {
                auto done = std::move(pickDone);
                pickDone = nullptr;
                const std::string path = m.str("path");
                if (done && !path.empty()) done(path);
            }
            else if (t == "drawn") { inFlight = std::max(0, inFlight - 1); return; } // the page drew a frame: the next may go
            else if (t == "quit") app->requestQuit();
            dirty = true;
        }

        /** A file to open or save, asked on the page: a path on this machine (the GTK window asks its file chooser). */
        void ask(const std::string &kind, const std::string &title, const std::string &suggested, std::function<void(const std::string &)> done)
        {
            pickDone = std::move(done);
            sendText("{\"t\":\"pick\",\"kind\":" + jsonString(kind) + ",\"title\":" + jsonString(title) + ",\"suggested\":" + jsonString(suggested) + "}");
        }

        // ── HTTP ──
        void serveHttp(Conn &c)
        {
            const size_t end = c.in.find("\r\n\r\n");
            if (end == std::string::npos) return;
            const std::string head = c.in.substr(0, end);
            c.in.erase(0, end + 4);
            std::istringstream hs(head);
            std::string method, path;
            hs >> method >> path;
            std::string key, line;
            while (std::getline(hs, line))
            {
                std::string lower = line;
                std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
                if (lower.rfind("sec-websocket-key:", 0) == 0)
                {
                    key = line.substr(18);
                    key.erase(0, key.find_first_not_of(" \t"));
                    key.erase(key.find_last_not_of(" \t\r") + 1);
                }
            }
            if (path == "/ws" && !key.empty())
            {
                // RFC 6455: the accept key is base64(SHA-1(key + the GUID))
                const std::string src = key + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
                GChecksum *sha = g_checksum_new(G_CHECKSUM_SHA1);
                g_checksum_update(sha, (const guchar *)src.data(), (gssize)src.size());
                guint8 digest[20];
                gsize len = sizeof digest;
                g_checksum_get_digest(sha, digest, &len);
                g_checksum_free(sha);
                gchar *b64 = g_base64_encode(digest, len);
                c.out += "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " +
                         std::string(b64) + "\r\n\r\n";
                g_free(b64);
                c.ws = true;
                if (page >= 0 && page != c.fd) // one page drives: the newest; the old one is told
                    for (auto &o : conns)
                        if (o.fd == page) { o.out += wsFrame(1, "{\"t\":\"replaced\"}") + wsFrame(8, ""); o.closing = true; }
                page = c.fd;
                full = dirty = true;
                inFlight = 0;
                title.clear();
                std::printf("solaris-web: a page connected\n");
                std::fflush(stdout);
                cursor.clear();
                return;
            }
            std::string file = path == "/" ? "/index.html" : path;
            if (file.find("..") != std::string::npos) file = "/index.html";
            std::ifstream f(webDir + file, std::ios::binary);
            if (!f)
            {
                c.out += "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
                c.closing = true;
                return;
            }
            std::stringstream body;
            body << f.rdbuf();
            const std::string b = body.str();
            const std::string type = file.size() > 3 && file.compare(file.size() - 3, 3, ".js") == 0 ? "text/javascript"
                                   : file.size() > 4 && file.compare(file.size() - 4, 4, ".svg") == 0 ? "image/svg+xml"
                                                                                                  : "text/html; charset=utf-8";
            c.out += "HTTP/1.1 200 OK\r\nContent-Type: " + type + "\r\nCache-Control: no-store\r\nContent-Length: " + std::to_string(b.size()) +
                     "\r\nConnection: close\r\n\r\n" + b;
            c.closing = true;
        }

        void serveWs(Conn &c)
        {
            while (c.in.size() >= 2)
            {
                const unsigned char b0 = (unsigned char)c.in[0], b1 = (unsigned char)c.in[1];
                const int op = b0 & 0x0f;
                uint64_t n = b1 & 0x7f;
                size_t at = 2;
                if (n == 126) { if (c.in.size() < 4) return; n = ((unsigned char)c.in[2] << 8) | (unsigned char)c.in[3]; at = 4; }
                else if (n == 127)
                {
                    if (c.in.size() < 10) return;
                    n = 0;
                    for (int k = 0; k < 8; ++k) n = (n << 8) | (unsigned char)c.in[2 + k];
                    at = 10;
                }
                const bool masked = (b1 & 0x80) != 0;
                if (c.in.size() < at + (masked ? 4 : 0) + n) return;
                std::string payload = c.in.substr(at + (masked ? 4 : 0), (size_t)n);
                if (masked)
                    for (size_t k = 0; k < payload.size(); ++k) payload[k] ^= c.in[at + (k & 3)];
                c.in.erase(0, at + (masked ? 4 : 0) + (size_t)n);
                if (op == 8) { c.out += wsFrame(8, ""); c.closing = true; return; }
                if (op == 9) { c.out += wsFrame(10, payload); continue; }
                if (op == 1 && c.fd == page) onMessage(payload);
            }
        }

        bool listen(const std::string &bind, int port, std::string &err)
        {
            listenFd = ::socket(AF_INET, SOCK_STREAM, 0);
            int one = 1;
            setsockopt(listenFd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons((uint16_t)port);
            if (inet_pton(AF_INET, bind.c_str(), &a.sin_addr) != 1) { err = "not an address: " + bind; return false; }
            if (::bind(listenFd, (sockaddr *)&a, sizeof a) != 0 || ::listen(listenFd, 8) != 0)
            {
                err = "port " + std::to_string(port) + ": " + std::strerror(errno);
                return false;
            }
            fcntl(listenFd, F_SETFL, O_NONBLOCK);
            return true;
        }

        /** Sockets ready within `waitMs`: accepted, read, written, closed. */
        void pollOnce(int waitMs)
        {
            std::vector<pollfd> fds;
            fds.push_back({listenFd, POLLIN, 0});
            for (const auto &c : conns) fds.push_back({c.fd, (short)(POLLIN | (c.out.empty() ? 0 : POLLOUT)), 0});
            ::poll(fds.data(), (nfds_t)fds.size(), waitMs);
            if (fds[0].revents & POLLIN)
                for (int fd; (fd = ::accept(listenFd, nullptr, nullptr)) >= 0;)
                {
                    fcntl(fd, F_SETFL, O_NONBLOCK);
                    int one = 1;
                    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
                    conns.push_back(Conn{fd});
                }
            for (size_t k = 1; k < fds.size(); ++k)
            {
                Conn *c = nullptr;
                for (auto &x : conns)
                    if (x.fd == fds[k].fd) c = &x;
                if (!c) continue;
                if (fds[k].revents & (POLLIN | POLLHUP | POLLERR))
                {
                    char buf[65536];
                    const ssize_t n = ::recv(c->fd, buf, sizeof buf, 0);
                    if (n <= 0) { if (n == 0 || (errno != EAGAIN && errno != EWOULDBLOCK)) { c->closing = true; c->out.clear(); } }
                    else
                    {
                        c->in.append(buf, (size_t)n);
                        if (c->ws) serveWs(*c);
                        else serveHttp(*c);
                    }
                }
                if ((fds[k].revents & POLLOUT) && !c->out.empty())
                {
                    const ssize_t n = ::send(c->fd, c->out.data(), c->out.size(), MSG_NOSIGNAL);
                    if (n > 0) c->out.erase(0, (size_t)n);
                    else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK) { c->closing = true; c->out.clear(); }
                }
            }
            // gone: closed and flushed
            for (size_t k = 0; k < conns.size();)
                if (conns[k].closing && conns[k].out.empty())
                {
                    ::close(conns[k].fd);
                    if (conns[k].fd == page) page = -1;
                    conns.erase(conns.begin() + (long)k);
                }
                else ++k;
        }
    };

    volatile sig_atomic_t gStop = 0;
}

int main(int argc, char **argv)
{
    std::string bind = "127.0.0.1", song;
    int port = 8796;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--port" && i + 1 < argc) port = std::atoi(argv[++i]);
        else if (a == "--bind" && i + 1 < argc) bind = argv[++i];
        else if (a == "-h" || a == "--help")
        {
            std::printf("solaris-web [--port 8796] [--bind 127.0.0.1] [song.slp] — Solaris in a browser, the window's UI\n");
            return 0;
        }
        else song = a;
    }
    signal(SIGPIPE, SIG_IGN);
    signal(SIGINT, [](int) { gStop = 1; });
    signal(SIGTERM, [](int) { gStop = 1; });
    arstro::cosmo_v2::registerEmbeddedFonts(); // the window's own type, so the page's pixels are the window's

    auto web = std::make_unique<Web>();
    Web *w = web.get();
    w->webDir = SOLARIS_WEBFACE_DIR;
    AppHooks hooks;
    hooks.model = [w]() -> const solaris::AppModel & { return w->svc.model(); };
    hooks.dispatch = [w](const std::string &line, std::string &err) { return w->svc.dispatchText(line, err); };
    hooks.deviceSample = [w](const std::string &dv, std::vector<float> &mono, double &rate) { return w->svc.deviceSample(dv, mono, rate); };
    hooks.deviceSpectrum = [w](const std::string &dv, float *db, int points) { return w->svc.deviceSpectrum(dv, db, points); };
    hooks.filePeaks = [w](const std::string &src, std::shared_ptr<const std::vector<float>> &p, double &ps) { return w->svc.filePeaks(src, p, ps); }; // R-UI-34
    w->app = std::make_unique<App>(hooks, (double)w->cssW, (double)w->cssH);
    w->svc.subscribe([w](const solaris::Event &e) {
        if (w->app && e.kind == solaris::Event::Kind::RenderFinished) w->app->renderFinished(e.field("out"), e.field("peak"));
    });
    const char *home = std::getenv("HOME");
    const std::string music = std::string(home ? home : ".") + "/Music/Solaris/";
    w->app->onPickSongToOpen = [w, music] { w->ask("open", "Open song", music, [w](const std::string &p) { w->app->openSongPicked(p); }); };
    w->app->onPickSongToCreate = [w, music] { w->ask("save", "New song", music + "Untitled.slp", [w](const std::string &p) { w->app->newSongPicked(p); }); };
    w->app->onPickSave = [w, music](const std::string &title, const std::string &suggested, std::function<void(const std::string &)> done) {
        w->ask("save", title, suggested.find('/') == std::string::npos ? music + suggested : suggested, std::move(done));
    };
    w->app->onPickFile = [w](const std::string &title, std::function<void(const std::string &)> done) { w->ask("open", title, "", std::move(done)); };
    w->app->onPickDirectory = [w](const std::string &title, std::function<void(const std::string &)> done) { w->ask("folder", title, "", std::move(done)); };
    w->app->onPickFolder = [w](std::function<void(const std::string &)> done) { w->ask("folder", "Add a sample folder", "", std::move(done)); };
    // R-UI-41: a field's copy reaches the browser's clipboard; its paste is the last thing copied HERE (the page is not
    // asked for the browser's, which needs its permission)
    static std::string copied;
    artboard::Clipboard::install([] { return copied; }, [w](const std::string &text) {
        copied = text;
        w->sendText("{\"t\":\"copy\",\"text\":" + jsonString(text) + "}");
    });
    w->app->onCopy = [w](const std::string &text) { w->sendText("{\"t\":\"copy\",\"text\":" + jsonString(text) + "}"); };
    w->app->onQuit = [] { gStop = 1; };
    if (const char *lang = std::getenv("LANG")) w->app->setOsLanguage(lang);
    if (!song.empty())
    {
        std::string err;
        if (!w->svc.dispatchText("project open \"" + song + "\"", err)) std::fprintf(stderr, "solaris-web: %s\n", err.c_str());
    }
    std::string err;
    if (!w->listen(bind, port, err))
    {
        std::fprintf(stderr, "solaris-web: %s\n", err.c_str());
        return 1;
    }
    std::printf("solaris-web: http://%s:%d/\n", bind.c_str(), port);
    std::fflush(stdout);
    while (!gStop)
    {
        w->pollOnce(8);
        w->svc.pump();
        const double now = nowMs();
        // a frame when something moved or was touched, at most every 16 ms, and not onto a page that is behind
        if ((w->dirty || w->app->needsRedraw(now)) && now - w->lastFrameMs >= 16.0 && w->backlog() < kBacklog && w->inFlight < kInFlight)
        {
            w->lastFrameMs = now;
            w->frame();
        }
    }
    return 0;
}
