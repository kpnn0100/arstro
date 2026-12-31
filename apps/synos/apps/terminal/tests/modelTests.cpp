/* synos.terminal — the emulator, the keys and the remote's protocol, without a window. */
#include "model/Keys.h"
#include "model/Remote.h"
#include <cstdio>
#include <cstring>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
using namespace arstro::terminal;

static int gFailed = 0, gChecks = 0;
#define CHECK(c) do { ++gChecks; if (!(c)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define SAME(a, b) do { ++gChecks; const std::string x_ = (a), y_ = (b); if (x_ != y_) { ++gFailed; std::printf("FAIL %s:%d  %s\n  got  '%s'\n  want '%s'\n", __FILE__, __LINE__, #a, x_.c_str(), y_.c_str()); } } while (0)

static void letters_and_lines()
{
    Screen s(10, 4);
    s.feed("hello\r\nworld\x1b[31mX");
    SAME(s.text(0), "hello");
    SAME(s.text(1), "worldX");
    CHECK(s.line(1)[5].fg == indexed(1) && s.cursorX() == 6 && s.cursorY() == 1);
    // The last column holds its letter; only the next one makes a new line.
    s.feed("\x1b[0m\r\n0123456789");
    CHECK(s.cursorY() == 2 && s.cursorX() == 9);
    s.feed("a");
    SAME(s.text(3), "a");
    s.feed("\r\nb\r\nc");
    SAME(s.text(0), "0123456789");
    CHECK(s.kept().size() == 2 && s.scrolledUp() == 2 && s.kept()[0].size() == 5);
    // In pieces of one byte, with letters of several.
    Screen v(20, 2);
    const std::string t = "Tiếng Việt 漢字 \x1b[1;38;2;1;2;3mđỏ";
    for (char c : t) v.feed(&c, 1);
    SAME(v.text(0), "Tiếng Việt 漢字 đỏ");
    CHECK(v.line(0)[11].look & Wide && v.line(0)[12].look & WideTail && v.line(0)[16].fg == rgb(1, 2, 3) && v.line(0)[16].look & Bold);
    v.feed("\r\ne\xCC\x81!");
    SAME(v.text(1), "e\xCC\x81!");
    v.feed("\r\n\xFF\xC3(");
    SAME(v.text(1), "\xEF\xBF\xBD\xEF\xBF\xBD(");
}

static void sequences()
{
    Screen s(10, 5);
    s.feed("aaaaa\r\nbbbbb\r\nccccc\r\nddddd\r\neeeee");
    s.feed("\x1b[2;2H\x1b[K\x1b[4;3H\x1b[1K\x1b[3;1H\x1b[2P");
    SAME(s.text(1), "b");
    SAME(s.text(3), "   dd");
    SAME(s.text(2), "ccc");
    s.feed("\x1b[2;4r\x1b[2;1H\x1b[M");           // a region, and a line taken out of it
    SAME(s.text(1), "ccc");
    SAME(s.text(3), "");
    SAME(s.text(4), "eeeee");
    CHECK(s.kept().empty());
    s.feed("\x1b[r\x1b[1;1H\x1b[2L\x1b[2@xy");
    SAME(s.text(0), "xy");
    SAME(s.text(2), "aaaaa");
    s.feed("\x1b[5;1H\x1b[2J");
    for (int i = 0; i < 5; ++i) SAME(s.text(i), "");
    // A program's own screen comes and goes, and what was there is there again.
    s.feed("\x1b[Hprompt$ \x1b[?1049h\x1b[Hvim\x1b[?1h\x1b[?25l");
    CHECK(s.alternate() && s.cursorKeys() && !s.cursorShown());
    s.feed("\r\n\r\n\r\n\r\n\r\n\r\n");
    CHECK(s.kept().empty());
    s.feed("\x1b[?1049l\x1b[?1l\x1b[?25h");
    SAME(s.text(0), "prompt$");
    CHECK(!s.alternate() && s.cursorX() == 8 && s.cursorY() == 0);
    s.feed("\x1b]0;user@host: ~\x07\x1b]2;second\x1b\\ok");
    SAME(s.title(), "second");
    SAME(s.text(0), "prompt$ ok");
    s.feed("\x1b(0lqk\x1b(B");
    CHECK(s.line(1)[0].cp == 0x250C || s.line(0)[9].cp == 0x250C || s.text(1).find("\xE2\x94\x80") != std::string::npos);
    // What is not spoken here is not taken for something else.
    Screen q(10, 2);
    q.feed("\x1b[>4;1m\x1b[>1u\x1b[?u\x1b[<u\x1bP+q544e\x1b\\\x1b[ q\x1b_hidden\x1b\\ok");
    SAME(q.text(0), "ok");
    CHECK(!(q.line(0)[0].look & Underline));
    // Faults: numbers without end, a sequence cut by a letter that ends it, everything out of range.
    q.feed("\x1b[99999999999;99999999A\x1b[999C\x1b[999B\x1b[0;0H\x1b[38;5m\x1b[48;2;1mz\x1b[999@\x1b[999P\x1b[999L\x1b[999M\x1b[999X\x1b[999S\x1b[999T\x1b[9;1r\x1b[999Z\x1b[999I\x1b[99999b");
    std::string noise;
    unsigned seed = 7;
    for (int i = 0; i < 200000; ++i) { seed = seed * 1103515245u + 12345u; noise += (seed >> 16) % 5 ? (char)(seed >> 17) : "\x1b[;0123456789HJKmhlrLMP@?"[(seed >> 18) % 25]; }
    Screen n(37, 11);
    n.feed(noise);
    for (int i = 1; i < 60; ++i) { n.resize(i * 7 % 90, i * 5 % 40); n.feed(noise.substr((size_t)i * 900, 900)); }
    CHECK(n.cursorX() < n.cols() && n.cursorY() < n.rows() && (int)n.line(n.rows() - 1).size() == n.cols());
}

static void answers()
{
    Screen s(80, 24);
    std::string out;
    s.feed("\x1b[6n");  // nobody answers: nothing happens
    s.onReply = [&](const std::string &r) { out += r + "|"; };
    s.feed("\x1b[5;7H\x1b[6n\x1b[5n\x1b[c\x1b[?2004h\x1b[?2004$p\x1b[?9999$p");
    SAME(out, "\x1b[5;7R|\x1b[0n|\x1b[?62;22c|\x1b[?2004;1$y|\x1b[?9999;0$y|");
}

static void sizes()
{
    Screen s(20, 6);
    s.feed("1\r\n2\r\n3\r\n4\r\n5\r\n$ ");
    s.resize(20, 3);  // the keyboard rises: the prompt stays
    SAME(s.text(2), "$");
    CHECK(s.cursorY() == 2 && s.kept().size() == 3);
    s.resize(20, 6);  // and goes: everything is where it was
    SAME(s.text(0), "1");
    CHECK(s.cursorY() == 5 && s.kept().empty());
    Screen e(20, 6);
    e.feed("$ ");
    e.resize(20, 3);  // nothing was written below: nothing goes up
    CHECK(e.kept().empty() && e.cursorY() == 0);
    for (int i = 0; i < 5000; ++i) e.feed("line\r\n");
    CHECK(e.kept().size() == Screen::kKept);
}

static void keys()
{
    const auto k = [](const std::string &n, bool app = false) { Held h; const std::string b = takeHeld(n, h); return bytesFor(b, h, app); };
    SAME(k("up"), "\x1b[A");
    SAME(k("up", true), "\x1bOA");
    SAME(k("ctrl-left", true), "\x1b[1;5D");
    SAME(k("shift-tab"), "\x1b[Z");
    SAME(k("ctrl-c"), "\x03");
    SAME(k("alt-b"), "\x1b" "b");
    SAME(k("ctrl-alt-x"), "\x1b\x18");
    SAME(k("ctrl-["), "\x1b");
    SAME(k("ctrl-space"), std::string(1, '\0'));
    SAME(k("backspace"), "\x7f");
    SAME(k("enter"), "\r");
    SAME(k("page-up"), "\x1b[5~");
    SAME(k("f1"), "\x1bOP");
    SAME(k("shift-f5"), "\x1b[15;2~");
    SAME(k("delete"), "\x1b[3~");
    SAME(k("-"), "-");
    SAME(bytesFor("é", {}, false), "é");
}

/** The remote's side of the socket, by hand. */
struct Wire
{
    std::string path = "/tmp/synos-term-" + std::to_string(::getpid()) + ".sock", in;
    int listener = -1, fd = -1;
    Wire()
    {
        listener = ::socket(AF_UNIX, SOCK_STREAM, 0);
        sockaddr_un a{};
        a.sun_family = AF_UNIX;
        std::strcpy(a.sun_path, path.c_str());
        ::unlink(path.c_str());
        CHECK(::bind(listener, (sockaddr *)&a, sizeof a) == 0 && ::listen(listener, 2) == 0);
    }
    ~Wire() { hang(); ::close(listener); ::unlink(path.c_str()); }
    void take() { fd = ::accept(listener, nullptr, nullptr); }
    void hang() { if (fd >= 0) ::close(fd); fd = -1; in.clear(); }
    void send(char type, const std::string &p)
    {
        std::string f(1, type);
        for (int s = 24; s >= 0; s -= 8) f += (char)(p.size() >> s & 255);
        f += p;
        CHECK(::send(fd, f.data(), f.size(), 0) == (ssize_t)f.size());
    }
    void out(int id, uint64_t at, const std::string &b)
    {
        std::string p(1, (char)id);
        for (int s = 56; s >= 0; s -= 8) p += (char)(at >> s & 255);
        send(3, p + b);
    }
    std::string heard()
    {
        char b[65536];
        const ssize_t n = ::recv(fd, b, sizeof b, MSG_DONTWAIT);
        return n > 0 ? std::string(b, (size_t)n) : "";
    }
};

static void remote()
{
    Wire w;
    Remote r(w.path, "A");
    int opened = -1, gone = -1;
    std::string error;
    r.onOpened = [&](int id) { opened = id; };
    r.onGone = [&](int id) { gone = id; };
    r.onError = [&](const std::string &e) { error = e; };
    double now = 0;
    const auto turn = [&] { now += 1100; return r.poll(now); };
    turn();
    w.take();
    CHECK(r.connected() && !r.listed());
    std::string h = w.heard();
    CHECK(h.find("\"op\":\"hello\"") != std::string::npos && h.find("\"op\":\"term.list\"") != std::string::npos);
    w.send(1, R"({"id":2,"ok":true,"data":{"terminals":[{"term":3,"cols":100,"rows":30,"viewers":1}]}})");
    turn();
    CHECK(r.listed() && r.shells().size() == 1 && r.shell(3)->cols == 100 && !r.shell(3)->ours);
    // Going on with one that somebody else began: the old output, whose questions were answered then.
    r.attach(3);
    r.attach(3);
    turn();
    h = w.heard();
    CHECK(h.find("term.attach") != std::string::npos && h.find("term.attach") == h.rfind("term.attach"));
    w.send(1, R"({"id":3,"ok":true,"data":{"term":3,"start":1000,"gap":true,"replayed":9,"cols":100,"rows":30}})");
    w.out(3, 1000, "old\x1b[6n\r\n");
    turn();
    turn();
    CHECK(w.heard().empty());
    w.out(3, 1009, "new\x1b[6n");
    turn();
    SAME(r.shell(3)->screen->text(0), "old");
    SAME(r.shell(3)->screen->text(1), "new");
    turn();
    CHECK(w.heard().find("\x1b[2;4R") != std::string::npos);
    w.out(3, 1009, "new\x1b[6n!");                 // the beginning was read already
    turn();
    SAME(r.shell(3)->screen->text(1), "new!");
    // Two look at it: the other one answers.
    w.send(1, R"({"ev":"state","topic":"terminals","data":[{"term":3,"cols":60,"rows":20,"viewers":2}]})");
    w.out(3, 1017, "\x1b[6n");
    turn();
    turn();
    CHECK(w.heard().empty() && r.shell(3)->screen->cols() == 60);
    r.resize(3, 80, 24);
    r.write(3, "ls\r");
    turn();
    h = w.heard();
    CHECK(h.find("term.resize") != std::string::npos && h.find(std::string("\x02\0\0\0\x04\x03ls\r", 9)) != std::string::npos);
    // The connection breaks, and the shell goes on where it was.
    w.hang();
    turn();
    CHECK(!r.connected() && r.shell(3) && r.shell(3)->screen);
    turn();
    w.take();
    w.send(1, R"({"ev":"state","topic":"terminals","data":[{"term":3,"cols":80,"rows":24,"viewers":0}]})");
    turn();
    r.attach(3);
    turn();
    CHECK(w.heard().find("\"since\":1021") != std::string::npos);
    // One of our own speaks before it is announced; then it ends.
    r.open(90, 25);
    w.out(5, 0, "$ ");
    turn();
    const std::string asked = w.heard();
    const size_t at = asked.rfind("\"id\":");
    w.send(1, "{\"id\":" + asked.substr(at + 5, asked.find('}', at) - at - 5) + ",\"ok\":true,\"data\":{\"term\":5}}");
    turn();
    CHECK(opened == 5 && r.shell(5)->ours);
    SAME(r.shell(5)->screen->text(0), "$");
    w.send(1, R"({"ev":"term.exit","term":5,"code":0})");
    turn();
    CHECK(gone == 5 && !r.shell(5));
    r.open(1, 1);
    turn();
    const std::string again = w.heard();
    const size_t a2 = again.rfind("\"id\":");
    w.send(1, "{\"id\":" + again.substr(a2 + 5, again.find('}', a2) - a2 - 5) + ",\"ok\":false,\"error\":\"too many shells (max 16)\"}");
    turn();
    SAME(error, "too many shells (max 16)");
    w.send(1, "not json");
    turn();
    CHECK(r.connected());
}

int main()
{
    letters_and_lines();
    sequences();
    answers();
    sizes();
    keys();
    remote();
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed != 0;
}
