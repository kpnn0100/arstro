/*
 *  synos-shell — the entry point (R-HOST-1, R-HOST-7).
 *
 *  Two ways to run the same host:
 *    - in a window (or borderless across a whole display) — what a device shows, and what a
 *      developer drives with a mouse standing in for a finger;
 *    - headless, from a script, on a virtual clock — every frame drawn by the same code into a
 *      plain surface, so a PNG from a test is what a screen would have shown.
 */
#include "HardwareKeys.h"
#include "ShellHost.h"
#include "../core/Paths.h"
#include "svc/Log.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

using namespace arstro::shell;

// ── which display, and starting at login (R-HOST-9, R-HOST-10) ─────────────────────────────
struct DisplayInfo
{
    std::string name;
    SDL_Rect bounds{0, 0, 0, 0};
};

static std::vector<DisplayInfo> findDisplays()
{
    std::vector<DisplayInfo> out;
    int count = 0;
    SDL_DisplayID *ids = SDL_GetDisplays(&count);
    for (int i = 0; ids && i < count; ++i)
    {
        DisplayInfo d;
        if (!SDL_GetDisplayBounds(ids[i], &d.bounds)) continue;
        const char *n = SDL_GetDisplayName(ids[i]);
        d.name = n && *n ? n : "display " + std::to_string(i);
        for (char &c : d.name)
            if (c == '|' || c == '"' || c == ':' || (unsigned char)c < 0x20) c = ' ';  // the list's own marks
        out.push_back(d);
    }
    SDL_free(ids);
    return out;
}

/** "0:DP-1 2560x1440|1:HDMI-1 1920x1080" — what the setting `displays` holds. */
static std::string displayList(const std::vector<DisplayInfo> &ds)
{
    std::string out;
    for (size_t i = 0; i < ds.size(); ++i)
        out += (i ? "|" : "") + std::to_string(i) + ":" + ds[i].name + " " + std::to_string(ds[i].bounds.w) + "x" + std::to_string(ds[i].bounds.h);
    return out;
}

/** The setting `display` → an index: auto, a number, or a name. Not there → `otherwise`, said once. */
static int chooseDisplay(const std::string &wanted, const std::vector<DisplayInfo> &ds, int otherwise)
{
    const int last = (int)ds.size() - 1;
    otherwise = std::min(std::max(otherwise, 0), std::max(last, 0));
    if (wanted.empty() || wanted == "auto") return otherwise;
    if (wanted.find_first_not_of("0123456789") == std::string::npos)
    {
        const int n = std::atoi(wanted.c_str());
        if (n <= last) return n;
    }
    else
        for (int i = 0; i <= last; ++i)
            if (ds[(size_t)i].name == wanted) return i;
    std::fprintf(stderr, "synos-shell: display '%s' is not there; using display %d\n", wanted.c_str(), otherwise);
    return otherwise;
}

static void placeWindow(SDL_Window *window, const SDL_Rect &b, bool fullscreen, int w, int h)
{
    if (fullscreen)
    {
        // A Wayland desktop places windows itself: there the only way onto a chosen screen is to be a
        // full-screen window and ask for a position inside that screen. UNVERIFIED on a real Wayland
        // desktop; X11 and a bare display device take the plain move below.
        const char *driver = SDL_GetCurrentVideoDriver();
        if (driver && std::strcmp(driver, "wayland") == 0) SDL_SetWindowFullscreen(window, true);
        SDL_SetWindowSize(window, b.w, b.h);
        SDL_SetWindowPosition(window, b.x, b.y);
    }
    else
        SDL_SetWindowPosition(window, b.x + (b.w - w) / 2, b.y + (b.h - h) / 2);
}

/** The desktop's own "start this at login" entry, in the user's folder: written or removed, never as root.
 *  A headless shell touches it only when a test names the folder. */
static void writeAutostart(bool on, bool headless)
{
    namespace fs = std::filesystem;
    std::string dir;
    if (const char *t = std::getenv("SYNOS_AUTOSTART_DIR")) dir = t;
    else if (headless) return;
    else if (const char *x = std::getenv("XDG_CONFIG_HOME"); x && *x) dir = std::string(x) + "/autostart";
    else if (const char *home = std::getenv("HOME")) dir = std::string(home) + "/.config/autostart";
    if (dir.empty()) return;
    const std::string file = dir + "/synos.desktop";
    std::error_code ec;
    if (!on) { fs::remove(file, ec); return; }
    fs::create_directories(dir, ec);
    const std::string here = programDir();
    const bool session = fs::exists(here + "/synos-session", ec);
    std::ofstream out(file + ".tmp");
    out << "[Desktop Entry]\nType=Application\nName=synos\nComment=Written by the synos setting autostart; set autostart=false removes it.\n"
        << "Exec=\"" << here << (session ? "/synos-session\"" : "/synos-shell\" --fullscreen") << "\nX-GNOME-Autostart-enabled=true\n";
    out.close();
    if (out) fs::rename(file + ".tmp", file, ec);
    if (!out || ec) std::fprintf(stderr, "synos-shell: cannot write %s\n", file.c_str());
}

static void usage()
{
    std::puts(
        "synos-shell — the synos touch shell\n"
        "\n"
        "  synos-shell [--display N] [--fullscreen | --size WxH] [--scale S]\n"
        "               [--apps DIR[:DIR…]] [--config FILE] [--control SOCKET] [--script FILE]\n"
        "               [--services DIR]\n"
        "  synos-shell --headless --size WxH --script FILE [--scale S] [--apps DIR]\n"
        "\n"
        "  --display N     put the window on display N (0 is the first); without it the setting\n"
        "                  `display` decides (auto, a number or a display's name)\n"
        "  --fullscreen    cover that display, borderless\n"
        "  --size WxH      window size in pixels (default 1280x800)\n"
        "  --scale S       pixels per dp (default: from the screen size)\n"
        "  --apps DIRS     where app bundles are installed (default: ~/.local/share/synos/apps, then\n"
        "                  <prefix>/lib/synos/apps beside this program, then /opt/synos/apps)\n"
        "  --config FILE   settings file (default: ~/.config/synos/shell.conf; headless: none)\n"
        "  --control PATH  listen for control lines on this socket (see synos-cc api; default:\n"
        "                  $SYNOS_RUNTIME_DIR or $XDG_RUNTIME_DIR/synos, shell.sock; headless: none)\n"
        "  --services DIR  where synos-audio, -video, -clock, -guard and -net are (default: the directory of\n"
        "                  the control socket; headless: none, so a test never meets a real service)\n"
        "  --machine ROOT  read battery and devices under ROOT (default: /; headless: not read)\n"
        "  --script FILE   run control lines from a file; `wait <ms>` lets time pass\n"
        "  --headless      no window: draw into memory on a virtual clock (needs --script)\n"
        "\n"
        "Keys in a window: Esc back · Home/F1 home · F2 recents · F3 shade · Ctrl+Q quit\n"
        "While a text field has the focus the other keys write in it.");
}

static bool saveShot(SDL_Renderer *r, const std::string &path)
{
    SDL_Surface *raw = SDL_RenderReadPixels(r, nullptr);
    if (!raw) return false;
    SDL_Surface *argb = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888);
    SDL_DestroySurface(raw);
    if (!argb) return false;
    const bool ok = writePng(path, argb->pixels, argb->w, argb->h, argb->pitch);
    SDL_DestroySurface(argb);
    return ok;
}

int main(int argc, char **argv)
{
    int display = 0, w = 1280, h = 800;
    bool fullscreen = false, headless = false, displayGiven = false;
    std::string script;
    HostOptions opt;
    bool configGiven = false, controlGiven = false, servicesGiven = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        const auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--display") { display = std::atoi(next().c_str()); displayGiven = true; }
        else if (a == "--fullscreen") fullscreen = true;
        else if (a == "--headless") headless = true;
        else if (a == "--size") { if (std::sscanf(next().c_str(), "%dx%d", &w, &h) != 2) { usage(); return 2; } }
        else if (a == "--scale") opt.scale = std::atof(next().c_str());
        else if (a == "--config") { opt.configPath = next(); configGiven = true; }
        else if (a == "--control") { opt.controlPath = next(); controlGiven = true; }
        else if (a == "--services") { opt.servicesDir = next(); servicesGiven = true; }
        else if (a == "--machine") { opt.machine = true; opt.machineRoot = next(); }
        else if (a == "--socket") opt.socketPath = next();
        else if (a == "--script") script = next();
        else if (a == "--apps")
        {
            std::string dirs = next(), part;
            for (size_t p = 0; p <= dirs.size(); ++p)
                if (p == dirs.size() || dirs[p] == ':') { if (!part.empty()) opt.appRoots.push_back(part); part.clear(); }
                else part += dirs[p];
        }
        else if (a == "--help" || a == "-h") { usage(); return 0; }
        else { std::fprintf(stderr, "synos-shell: unknown option '%s'\n\n", a.c_str()); usage(); return 2; }
    }
    if (headless && script.empty()) { std::fprintf(stderr, "synos-shell: --headless needs --script\n"); return 2; }
    if (!configGiven && !headless) opt.configPath = configFile();
    if (!controlGiven && !headless)
    {
        const std::string dir = runtimeDir();
        if (!dir.empty()) opt.controlPath = dir + "/shell.sock";
    }

    if (!servicesGiven && !headless) opt.servicesDir = runtimeDir();
    if (!headless) opt.machine = true;

    std::vector<std::string> lines;
    if (!script.empty())
    {
        std::ifstream in(script);
        if (!in) { std::fprintf(stderr, "synos-shell: cannot read script %s\n", script.c_str()); return 2; }
        for (std::string l; std::getline(in, l);)
            if (!l.empty() && l[0] != '#') lines.push_back(l);
    }

    if (!headless)
    {
        // Everything synos says is kept in one log that cannot fill the disk (R-LOG). Before SDL has threads.
        arstro::svc::captureOutput("shell", true);
        arstro::svc::openLog("shell");
        arstro::svc::note(std::string("started version=") + kShellVersion + " pid=" + std::to_string(::getpid()));
    }

    // Headless needs no SDL at all: frames are composited with Cairo.
    SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");  // the shell has its own
    if (!headless && !SDL_Init(SDL_INIT_VIDEO)) { std::fprintf(stderr, "synos-shell: SDL: %s\n", SDL_GetError()); return 1; }

    if (!headless && fullscreen) SDL_HideCursor();  // a touch screen has no pointer (R-HOST-11)

    SDL_Window *window = nullptr;
    int winW = w, winH = h;  // the size asked for a window, before a whole display replaces it
    SDL_Renderer *renderer = nullptr;
    if (!headless)
    {
        winW = w;
        winH = h;
        int count = 0;
        SDL_DisplayID *ids = SDL_GetDisplays(&count);
        SDL_Rect bounds{0, 0, w, h};
        const bool haveDisplay = ids && count > 0 && SDL_GetDisplayBounds(ids[std::min(std::max(display, 0), count - 1)], &bounds);
        SDL_free(ids);
        SDL_WindowFlags flags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
        int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
        if (fullscreen && haveDisplay)
        {
            // Borderless over the display rather than a mode switch: it never changes what the
            // rest of the desktop is doing, and on a device there is no desktop to disturb.
            flags |= SDL_WINDOW_BORDERLESS;
            w = bounds.w;
            h = bounds.h;
            x = bounds.x;
            y = bounds.y;
        }
        else
        {
            flags |= SDL_WINDOW_RESIZABLE;
            if (haveDisplay) { x = bounds.x + (bounds.w - w) / 2; y = bounds.y + (bounds.h - h) / 2; }
        }
        window = SDL_CreateWindow("synos", w, h, flags);
        if (window)
        {
            SDL_SetWindowPosition(window, x, y);
            renderer = SDL_CreateRenderer(window, nullptr);
            if (renderer) SDL_SetRenderVSync(renderer, 1);
        }
    }
    if (!renderer && !headless) { std::fprintf(stderr, "synos-shell: cannot create a renderer: %s\n", SDL_GetError()); SDL_Quit(); return 1; }

    int exitCode = 0;
    {
        ShellHost host(renderer, opt);
        // The window was made before the settings were read. Now that they are: tell the shell what
        // displays there are, and move to the one the setting names (--display wins at the start).
        const auto setting = [&](const char *key) { return host.service().model().settings.at(key); };
        std::vector<DisplayInfo> displays;
        std::string displayWanted = setting("display"), autostartSeen = setting("autostart");
        int displayNow = display;
        const auto reportDisplays = [&] {
            displays = findDisplays();
            if (!displays.empty()) host.runLine("display report \"" + displayList(displays) + "\"");
        };
        const auto moveTo = [&](int index) {
            if (!window || displays.empty()) return;
            displayNow = std::min(std::max(index, 0), (int)displays.size() - 1);
            placeWindow(window, displays[(size_t)displayNow].bounds, fullscreen, winW, winH);
        };
        if (!headless)
        {
            reportDisplays();
            const int first = std::min(std::max(display, 0), std::max((int)displays.size() - 1, 0));
            if (!displayGiven) { const int want = chooseDisplay(displayWanted, displays, 0); if (want != first) moveTo(want); else displayNow = first; }
        }
        int pw = w, ph = h;
        if (renderer) SDL_GetRenderOutputSize(renderer, &pw, &ph);
        host.resize(pw, ph);

        size_t pc = 0;          // next script line
        double waitUntil = 0.0; // script: time must pass before the next line
        double virtualNow = 1000.0;
        bool running = true, pressed = false;
        int fingers = 0;               // on the glass now
        SDL_FingerID secondFinger = 0;  // the one told to the app beside the first; 0 = none
        const double pxPerPoint = window ? SDL_GetWindowPixelDensity(window) : 1.0;

        while (running && !host.quitRequested())
        {
            const double now = headless ? virtualNow : (double)SDL_GetTicksNS() / 1e6;
            // Two settings the host itself carries out. Each acts when its value changes, never at
            // the start: a shell that only starts must not write into the user's folders.
            if (setting("display") != displayWanted)
            {
                displayWanted = setting("display");
                moveTo(chooseDisplay(displayWanted, displays, 0));
            }
            if (setting("autostart") != autostartSeen)
            {
                autostartSeen = setting("autostart");
                writeAutostart(autostartSeen == "true", headless);
            }
            if (!headless)
            {
                SDL_Event e;
                while (SDL_PollEvent(&e))
                {
                    switch (e.type)
                    {
                    case SDL_EVENT_QUIT: running = false; break;
                    case SDL_EVENT_DISPLAY_ADDED:
                    case SDL_EVENT_DISPLAY_REMOVED:
                        // A screen came or went: say so, and go (back) to the one that was asked for.
                        reportDisplays();
                        moveTo(chooseDisplay(displayWanted, displays, 0));
                        break;
                    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                        SDL_GetRenderOutputSize(renderer, &pw, &ph);
                        host.resize(pw, ph);
                        break;
                    // A mouse stands in for one finger. SDL also turns a real touch into these
                    // events, so one path serves both. The time is the event's own: several are read
                    // in one frame, and the speed of a flick is made from them.
                    case SDL_EVENT_MOUSE_BUTTON_DOWN:
                        if (e.button.button == SDL_BUTTON_LEFT)
                        {
                            pressed = true;
                            host.touch(TouchSample::Kind::Down, e.button.x * pxPerPoint, e.button.y * pxPerPoint, (double)e.button.timestamp / 1e6);
                        }
                        break;
                    case SDL_EVENT_MOUSE_MOTION:
                        if (pressed) host.touch(TouchSample::Kind::Move, e.motion.x * pxPerPoint, e.motion.y * pxPerPoint, (double)e.motion.timestamp / 1e6);
                        break;
                    case SDL_EVENT_MOUSE_BUTTON_UP:
                        if (e.button.button == SDL_BUTTON_LEFT && pressed)
                        {
                            pressed = false;
                            host.touch(TouchSample::Kind::Up, e.button.x * pxPerPoint, e.button.y * pxPerPoint, (double)e.button.timestamp / 1e6);
                        }
                        break;
                    // The first finger comes as a mouse, above. Of the others one is told to the app.
                    case SDL_EVENT_FINGER_DOWN:
                        if (e.tfinger.touchID == SDL_MOUSE_TOUCHID) break;
                        if (fingers++ > 0 && !secondFinger)
                        {
                            secondFinger = e.tfinger.fingerID;
                            host.secondTouch(TouchSample::Kind::Down, e.tfinger.x * pw, e.tfinger.y * ph, (double)e.tfinger.timestamp / 1e6);
                        }
                        break;
                    case SDL_EVENT_FINGER_MOTION:
                        if (secondFinger && e.tfinger.fingerID == secondFinger)
                            host.secondTouch(TouchSample::Kind::Move, e.tfinger.x * pw, e.tfinger.y * ph, (double)e.tfinger.timestamp / 1e6);
                        break;
                    case SDL_EVENT_FINGER_UP:
                    case SDL_EVENT_FINGER_CANCELED:
                        if (e.tfinger.touchID == SDL_MOUSE_TOUCHID) break;
                        fingers = std::max(0, fingers - 1);
                        if (secondFinger && e.tfinger.fingerID == secondFinger)
                        {
                            secondFinger = 0;
                            host.secondTouch(TouchSample::Kind::Up, e.tfinger.x * pw, e.tfinger.y * ph, (double)e.tfinger.timestamp / 1e6);
                        }
                        break;
                    case SDL_EVENT_TEXT_INPUT:
                    {
                        // Alt with a letter is a key for a terminal; its text would be typed a second time.
                        const SDL_Keymod mod = SDL_GetModState();
                        const bool key = host.terminal() && (mod & (SDL_KMOD_LALT | SDL_KMOD_CTRL)) && !(mod & (SDL_KMOD_RALT | SDL_KMOD_MODE));
                        if (host.writing() && !key) host.hardware(CommandKind::HardwareType, e.text.text);
                        break;
                    }
                    case SDL_EVENT_KEY_DOWN:
                        if (host.terminal() && !terminalKey(e.key.key, e.key.mod).empty())
                            host.hardware(CommandKind::HardwareKey, terminalKey(e.key.key, e.key.mod));
                        else if (host.writing() && !hardwareKey(e.key.key, e.key.mod).empty())
                            host.hardware(CommandKind::HardwareKey, hardwareKey(e.key.key, e.key.mod));
                        else if (e.key.key == SDLK_ESCAPE) host.runLine("nav back");
                        else if (e.key.key == SDLK_HOME || e.key.key == SDLK_F1) host.runLine("nav home");
                        else if (e.key.key == SDLK_F2) host.runLine("nav recents");
                        else if (e.key.key == SDLK_F3) host.runLine("shade toggle");
                        else if (e.key.key == SDLK_Q && (e.key.mod & SDL_KMOD_CTRL)) running = false;
                        break;
                    default: break;
                    }
                }
            }

            // The script: one line at a time, never while a scripted finger is still moving.
            while (pc < lines.size() && now >= waitUntil && !host.synthBusy())
            {
                const std::string &line = lines[pc++];
                if (line.compare(0, 5, "wait ") == 0) { waitUntil = now + std::atof(line.c_str() + 5); break; }
                const std::string reply = host.runLine(line);
                if (reply.compare(0, 6, "error:") == 0)
                {
                    std::fprintf(stderr, "%s: line %zu: %s\n  %s\n", script.c_str(), pc, line.c_str(), reply.c_str());
                    exitCode = 1;
                }
                else if (reply != "ok") std::fputs(reply.c_str(), stdout), std::fputc('\n', stdout);
                if (line.compare(0, 4, "tap ") == 0 || line.compare(0, 5, "hold ") == 0 || line.compare(0, 6, "swipe ") == 0 || line.compare(0, 5, "shot ") == 0) break;
            }

            host.frame(now);
            if (window && host.writing() != SDL_TextInputActive(window))
            {
                if (host.writing()) SDL_StartTextInput(window);
                else SDL_StopTextInput(window);
            }
            const std::string shot = host.takeShotRequest();
            if (!shot.empty())
            {
                cairo_surface_t *cv = host.canvas();
                const bool ok = headless ? (cv && cairo_surface_write_to_png(cv, shot.c_str()) == CAIRO_STATUS_SUCCESS)
                                         : saveShot(renderer, shot);
                if (!ok) { std::fprintf(stderr, "synos-shell: cannot write %s\n", shot.c_str()); exitCode = 1; }
            }
            if (renderer) SDL_RenderPresent(renderer);
            host.presented(now);

            if (headless)
            {
                virtualNow += 1000.0 / 60.0;
                usleep(2500);  // real time for the app processes to answer between virtual frames
                if (pc >= lines.size() && now >= waitUntil && !host.synthBusy()) running = false;
            }
        }
    }
    if (renderer) SDL_DestroyRenderer(renderer);
    if (window) SDL_DestroyWindow(window);
    if (!headless) SDL_Quit();
    arstro::svc::note("stopped code=" + std::to_string(exitCode));
    return exitCode;
}
