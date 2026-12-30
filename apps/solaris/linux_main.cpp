/*
 *  solaris — the GTK3 window (the host layer, docs/architecture.md).
 *
 *  The ONLY file with OS code in the GUI. It owns the window, the frame clock, the native file
 *  pickers, the codecs, the devices and the paths, and binds the app's two hooks to the service:
 *
 *      model     → SolarisService::model()
 *      dispatch  → SolarisService::dispatchText()   — the same text solaris-cc sends (R-G-4)
 *
 *  The service is pumped on every frame tick (the transport and the meters come back from the
 *  player through it); the window repaints only while the app says something is moving.
 *
 *      solaris [--control <socket>] [--live] [song.slp]
 *
 *  `--live` opens the song in Live acoustic (R-LIVE-4): what a small screen on a stand is started with.
 *
 *  `--control` opens the window to an agent (R-SVC-5): `solaris-cc attach <socket>` sends it command
 *  lines and reads its events (host/ControlServer.h) — the user watches the song being made.
 *
 *  R-ACCESS-1: the drawing area's accessible has one child, the host's ATK bridge (host/Accessibility.h), whose
 *  children are the App's accessible nodes — listed once a screen reader asks for the window, then re-read every
 *  200 ms and when the keyboard's focus moves; a screen reader's click and steps come back as the keyboard's.
 */
#include "../cosmo/SplashWindow.h"   // R-SPLASH: the opening splash, cosmo's widget in this app's brand
#include "App.h"
#include "AudioFiles.h"
#include "VideoFiles.h"
#include "ControlServer.h"
#include <algorithm>
#include <unistd.h>
#include "AgentRunner.h" // R-AGENT-3
#include "EmbeddedFonts.h"
#include "KeyInput.h"
#include "PluginInstance.h"
#include "Plugins.h"
#include "Machine.h"
#include "SolarisService.h"
#include "ServiceHost.h"
#ifdef SOLARIS_HAVE_PULSE
#include "AudioInPulse.h"
#include "AudioOutPulse.h"
#ifdef SOLARIS_HAVE_PIPEWIRE
#include "AudioInPipewire.h"
#include "AudioOutPipewire.h"
#endif
#ifdef SOLARIS_HAVE_ALSA
#include "MidiInAlsa.h"
#endif
#endif
#ifdef SOLARIS_HAVE_ATK
#include "Accessibility.h"
#endif
#include "../../core/Artboard/src/adapter/native/CairoTarget.h"
#include <gtk/gtk.h>
#ifdef SOLARIS_HAVE_ATK
#include <gtk/gtk-a11y.h>
#endif
#include <cmath>
#include <functional>
#include <memory>
#include <string>

using namespace arstro;
using arstro::solaris_ui::App;
using arstro::solaris_ui::AppHooks;

namespace
{
    constexpr int kW = 1440, kH = 900;

    struct Host
    {
        solaris::SolarisService svc{solaris_host::desktopServiceHost()};
        std::unique_ptr<App> app;
        artboard::CairoTarget target;
        GtkWidget *window = nullptr, *area = nullptr;
        gint64 startUs = 0;
        std::unique_ptr<solaris_host::ControlServer> control; // R-SVC-5: only with --control; last, so it goes first
        int cursor = -1;                                       // the cursor shown (R-UI-14)
        std::string title = "Solaris";                         // the title bar's words as last set (R-FAM-8)
        solaris_host::VideoReader video, thumbs;               // R-VIDEO-1: the Video window's decoder, and the lane's
        std::string videoFile, thumbFile;
#ifdef SOLARIS_HAVE_ATK
        solaris_host::AtkBridge a11y;                          // R-ACCESS-1: read only once a screen reader asks
        bool a11yAsked = false;
#endif
    };

    // R-UI-14: the App says what the pointer looks like; the window shows the OS's own cursor for it, when it changes
    void showCursor(Host *a)
    {
        const arstro::solaris_ui::Cursor c = a->app->cursor();
        if ((int)c == a->cursor) return;
        GdkWindow *w = gtk_widget_get_window(a->area);
        if (!w) return;
        a->cursor = (int)c;
        GdkCursor *cur = gdk_cursor_new_from_name(gdk_window_get_display(w), arstro::solaris_ui::cursorName(c));
        gdk_window_set_cursor(w, cur); // null: the parent's — the arrow
        if (cur) g_object_unref(cur);
    }

    double nowMs(const Host &a) { return a.startUs == 0 ? 0.0 : (g_get_monotonic_time() - a.startUs) / 1000.0; }

    std::string pick(Host *a, GtkFileChooserAction action, const char *title, const char *button, bool songs, const std::string &suggested)
    {
        GtkWidget *d = gtk_file_chooser_dialog_new(title, GTK_WINDOW(a->window), action, "_Cancel", GTK_RESPONSE_CANCEL, button,
                                                   GTK_RESPONSE_ACCEPT, nullptr);
        if (songs)
        {
            GtkFileFilter *f = gtk_file_filter_new();
            gtk_file_filter_set_name(f, "Solaris songs (.slp)");
            gtk_file_filter_add_pattern(f, "*.slp");
            gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), f);
        }
        if (action == GTK_FILE_CHOOSER_ACTION_SAVE)
        {
            gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
            gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), suggested.c_str());
        }
        std::string out;
        if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT)
            if (char *p = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d))) { out = p; g_free(p); }
        gtk_widget_destroy(d);
        gtk_widget_queue_draw(a->area);
        return out;
    }

#ifdef SOLARIS_HAVE_ATK
    // R-ACCESS-1: the App's list as the bridge's — and where the window is, and the keyboard's focus
    void readAccessibles(Host *a)
    {
        std::vector<solaris_host::A11yItem> items;
        for (const auto &n : a->app->accessibles())
        {
            solaris_host::A11yItem it;
            it.key = n.key;
            it.role = n.role;
            it.name = n.name;
            it.value = n.value;
            it.x = n.bounds.x;
            it.y = n.bounds.y;
            it.w = n.bounds.w;
            it.h = n.bounds.h;
            it.enabled = n.enabled;
            it.checked = n.checked;
            it.steps = (bool)n.step;
            items.push_back(std::move(it));
        }
        a->a11y.update(items, a->app->drawnUiScale());
        if (GdkWindow *w = gtk_widget_get_window(a->area))
        {
            gint x = 0, y = 0;
            gdk_window_get_origin(w, &x, &y);
            a->a11y.setOrigin(x, y);
        }
        a->a11y.focus(a->app->focusHeld() ? a->app->focusKey() : std::string());
    }

    gboolean onA11y(gpointer user)
    {
        readAccessibles(static_cast<Host *>(user));
        return G_SOURCE_CONTINUE;
    }
#endif

    gboolean onDraw(GtkWidget *, cairo_t *cr, gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        a->target.setContext(cr);
        a->app->render(a->target, nowMs(*a));
        return FALSE;
    }

    gboolean onTick(GtkWidget *, GdkFrameClock *, gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        a->svc.pump();
        if (a->app->needsRedraw(nowMs(*a))) gtk_widget_queue_draw(a->area);
        // R-FAM-8: the title bar follows the song and its unsaved state — set only when it changes
        if (const std::string title = a->app->windowTitle(); title != a->title)
        {
            a->title = title;
            gtk_window_set_title(GTK_WINDOW(a->window), title.c_str());
        }
        return G_SOURCE_CONTINUE;
    }

    gboolean onButton(GtkWidget *w, GdkEventButton *e, gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        if (e->type == GDK_2BUTTON_PRESS || e->type == GDK_3BUTTON_PRESS) return TRUE; // the app counts its own clicks
        gtk_widget_grab_focus(w);
        a->app->pointer(e->type == GDK_BUTTON_PRESS ? 0 : 2, e->x, e->y, e->button == 3 ? 2 : 0, nowMs(*a), (e->state & GDK_MOD1_MASK) != 0,
                        (e->state & GDK_SHIFT_MASK) != 0, (e->state & GDK_CONTROL_MASK) != 0);
        showCursor(a);
        gtk_widget_queue_draw(a->area);
        return TRUE;
    }

    gboolean onMotion(GtkWidget *, GdkEventMotion *e, gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        a->app->pointer(1, e->x, e->y, 0, nowMs(*a), (e->state & GDK_MOD1_MASK) != 0, (e->state & GDK_SHIFT_MASK) != 0,
                        (e->state & GDK_CONTROL_MASK) != 0);
        showCursor(a);
        gtk_widget_queue_draw(a->area);
        return TRUE;
    }

    gboolean onScroll(GtkWidget *, GdkEventScroll *e, gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        // D-5: Shift goes with the wheel (sideways in the roll and on the lanes), and a sideways scroll — a tilted
        // wheel, a touchpad's horizontal swipe — IS Shift+wheel: left = toward the start, as wheel-up is
        double dy = 0.0;
        bool sideways = (e->state & GDK_SHIFT_MASK) != 0;
        if (e->direction == GDK_SCROLL_UP) dy = 1.0;
        else if (e->direction == GDK_SCROLL_DOWN) dy = -1.0;
        else if (e->direction == GDK_SCROLL_LEFT) { dy = 1.0; sideways = true; }
        else if (e->direction == GDK_SCROLL_RIGHT) { dy = -1.0; sideways = true; }
        else if (e->direction == GDK_SCROLL_SMOOTH)
        {
            if (std::fabs(e->delta_x) > std::fabs(e->delta_y)) { dy = -e->delta_x; sideways = true; }
            else dy = -e->delta_y;
        }
        a->app->wheel(e->x, e->y, dy, (e->state & GDK_CONTROL_MASK) != 0, sideways, (e->state & GDK_MOD1_MASK) != 0); // Alt: R-ROLL-13
        gtk_widget_queue_draw(a->area);
        return TRUE;
    }

    // R-SVC-5: a line off the control socket lands in the SAME dispatchText a click uses, on the UI
    // thread between frames. Its own GLib timeout, not the frame clock, so an agent still drives a
    // window that is minimised or covered; ControlServer never blocks (a `wait` holds its queue).
    gboolean onControl(gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        if (a->control->poll(g_get_monotonic_time() / 1e6) > 0) gtk_widget_queue_draw(a->area);
        return G_SOURCE_CONTINUE;
    }

    void onSizeAllocate(GtkWidget *, GtkAllocation *alloc, gpointer user) { static_cast<Host *>(user)->app->setSize(alloc->width, alloc->height); }

    gboolean onKey(GtkWidget *w, GdkEventKey *e, gpointer user)
    {
        auto *a = static_cast<Host *>(user);
        artboard::KeyEvent ke;
        ke.type = artboard::KeyEvent::Type::Down;
        ke.shift = (e->state & GDK_SHIFT_MASK) != 0;
        ke.ctrl = (e->state & GDK_CONTROL_MASK) != 0;
        ke.alt = (e->state & GDK_MOD1_MASK) != 0;
        // R-SET-4: the KEY, not the character it makes — the keysym with no modifier, so Shift+1 is "Shift+1"
        guint base = e->keyval;
        gdk_keymap_translate_keyboard_state(gdk_keymap_get_for_display(gtk_widget_get_display(w)), e->hardware_keycode,
                                            (GdkModifierType)0, e->group, &base, nullptr, nullptr, nullptr);
        ke.keyCode = arstro::solaris_ui::keyCodeOfKeysym(base);
        bool handled = ke.keyCode && a->app->key(ke);
        // D-9: what the press types reaches a field being typed in (a rename, the tempo) — as Text, after the key
        const gunichar u = gdk_keyval_to_unicode(e->keyval);
        if (arstro::solaris_ui::keyTypes(u, ke.ctrl, ke.alt))
        {
            char utf8[8] = {0};
            g_unichar_to_utf8(u, utf8);
            artboard::KeyEvent text;
            text.type = artboard::KeyEvent::Type::Text;
            text.text = utf8;
            handled = a->app->key(text) || handled;
        }
        gtk_widget_queue_draw(a->area);
        return handled ? TRUE : FALSE;
    }
}

#ifdef SOLARIS_HAVE_ATK
// R-ACCESS-1: the drawing area, whose accessible's one child is the bridge's root — made when a screen reader asks
extern "C" {
typedef struct
{
    GtkDrawingArea parent;
} SolarisArea;
typedef struct
{
    GtkDrawingAreaClass parent_class;
} SolarisAreaClass;
typedef struct
{
    GtkWidgetAccessible parent;
} SolarisAreaAccessible;
typedef struct
{
    GtkWidgetAccessibleClass parent_class;
} SolarisAreaAccessibleClass;
}

G_DEFINE_TYPE(SolarisAreaAccessible, solaris_area_accessible, GTK_TYPE_WIDGET_ACCESSIBLE)
G_DEFINE_TYPE(SolarisArea, solaris_area, GTK_TYPE_DRAWING_AREA)

static Host *hostOf(AtkObject *o)
{
    GtkWidget *w = gtk_accessible_get_widget(GTK_ACCESSIBLE(o));
    return w ? static_cast<Host *>(g_object_get_data(G_OBJECT(w), "solaris-host")) : nullptr;
}

static void area_accessible_initialize(AtkObject *o, gpointer data)
{
    ATK_OBJECT_CLASS(solaris_area_accessible_parent_class)->initialize(o, data);
    atk_object_set_role(o, ATK_ROLE_PANEL);
    atk_object_set_name(o, "Solaris");
    if (Host *a = hostOf(o); a && !a->a11yAsked)
    {
        a->a11yAsked = true; // asked: the list kept current from now on
        atk_object_set_parent(a->a11y.root(), o);
        readAccessibles(a);
        g_timeout_add(200, onA11y, a);
    }
}

static gint area_accessible_n_children(AtkObject *o) { return hostOf(o) ? 1 : 0; }

static AtkObject *area_accessible_ref_child(AtkObject *o, gint i)
{
    Host *a = hostOf(o);
    return a && i == 0 ? (AtkObject *)g_object_ref(a->a11y.root()) : nullptr;
}

static void solaris_area_accessible_class_init(SolarisAreaAccessibleClass *k)
{
    AtkObjectClass *c = ATK_OBJECT_CLASS(k);
    c->initialize = area_accessible_initialize;
    c->get_n_children = area_accessible_n_children;
    c->ref_child = area_accessible_ref_child;
}

static void solaris_area_accessible_init(SolarisAreaAccessible *) {}

static void solaris_area_class_init(SolarisAreaClass *k)
{
    gtk_widget_class_set_accessible_type(GTK_WIDGET_CLASS(k), solaris_area_accessible_get_type());
}

static void solaris_area_init(SolarisArea *) {}
#endif

int main(int argc, char **argv)
{
    gtk_init(&argc, &argv);
    arstro::cosmo_v2::registerEmbeddedFonts();
    gboolean animations = TRUE;
    g_object_get(gtk_settings_get_default(), "gtk-enable-animations", &animations, nullptr);
    artboard::setReducedMotion(!animations); // the OS's "reduce motion" reaches every primitive (design rule §2.6)

    auto host = std::make_unique<Host>();
    Host *a = host.get();
    AppHooks hooks;
    hooks.model = [a]() -> const solaris::AppModel & { return a->svc.model(); };
    hooks.dispatch = [a](const std::string &line, std::string &err) { return a->svc.dispatchText(line, err); };
    hooks.deviceSample = [a](const std::string &dv, std::vector<float> &mono, double &rate) { return a->svc.deviceSample(dv, mono, rate); }; // R-INST-15
    hooks.deviceSpectrum = [a](const std::string &dv, float *db, int points) { return a->svc.deviceSpectrum(dv, db, points); };
    hooks.filePeaks = [a](const std::string &src, std::shared_ptr<const std::vector<float>> &p, double &ps) { return a->svc.filePeaks(src, p, ps); }; // R-UI-34             // R-UI-29
    a->app = std::make_unique<App>(hooks, (double)kW, (double)kH);
    // R-RENDER-4: the host hears the service's events; a render written is said in the window (the app links no service)
    a->svc.subscribe([a](const solaris::Event &e) {
        if (a->app && e.kind == solaris::Event::Kind::RenderFinished) a->app->renderFinished(e.field("out"), e.field("peak"));
    });
    // R-RENDER-5: a render holds this thread to its end — from inside it, at most ~30 times a second, the card is told
    // where it is and painted at once (expose only: no input, no timer, nothing re-enters the service)
    a->svc.onRenderProgress([a, last = -1e9](const solaris::SolarisService::RenderProgress &p) mutable {
        const double now = nowMs(*a);
        if (!a->app || !a->app->renderRunning() || (now - last < 33.0 && p.stage != "write")) return; // the window's own render only
        last = now;
        a->app->renderProgress(p.stage, p.fraction, p.songSec, p.songTotalSec, p.file, p.files, p.fileName, now);
        if (GdkWindow *w = gtk_widget_get_window(a->area))
        {
            gtk_widget_queue_draw(a->area);
            G_GNUC_BEGIN_IGNORE_DEPRECATIONS
            gdk_window_process_updates(w, TRUE);
            G_GNUC_END_IGNORE_DEPRECATIONS
            gdk_display_flush(gdk_window_get_display(w));
        }
    });
    a->app->onPickSongToOpen = [a] {
        const std::string p = pick(a, GTK_FILE_CHOOSER_ACTION_OPEN, "Open song", "_Open", true, std::string());
        if (!p.empty()) a->app->openSongPicked(p);
    };
    a->app->onPickSongToCreate = [a] {
        const std::string p = pick(a, GTK_FILE_CHOOSER_ACTION_SAVE, "New song", "_Create", true, "Untitled.slp");
        if (!p.empty()) a->app->newSongPicked(p);
    };
    a->app->onPickSave = [a](const std::string &title, const std::string &suggested, std::function<void(const std::string &)> done) {
        const bool song = suggested.size() > 4 && suggested.compare(suggested.size() - 4, 4, ".slp") == 0;
        const std::string p = pick(a, GTK_FILE_CHOOSER_ACTION_SAVE, title.c_str(), "_Save", song, suggested);
        if (!p.empty()) done(p);
    };
    // The clipboard the text fields copy to and paste from (Artboard's seam; R-UI-41): the desktop's.
    artboard::Clipboard::install(
        [] {
            gchar *t = gtk_clipboard_wait_for_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
            const std::string s = t ? t : "";
            g_free(t);
            return s;
        },
        [](const std::string &s) { gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), s.c_str(), (gint)s.size()); });
    a->app->onCopy = [](const std::string &text) {
        // R-UI-11: the clipboard is the host's (the core has none, R-SVC-4) — both selections, so a middle click pastes it too
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), text.c_str(), (gint)text.size());
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_PRIMARY), text.c_str(), (gint)text.size());
    };
#ifdef SOLARIS_HAVE_ATK
    // R-ACCESS-1: a screen reader's click and steps are the keyboard's; the focus said as it moves
    a->a11y.onActivate = [a](const std::string &key) {
        const bool ok = a->app->activateNode(key);
        gtk_widget_queue_draw(a->area);
        return ok;
    };
    a->a11y.onStep = [a](const std::string &key, int dir) {
        const bool ok = a->app->stepNode(key, dir, false);
        gtk_widget_queue_draw(a->area);
        return ok;
    };
    a->app->onFocusMoved = [a](const std::string &) {
        if (a->a11yAsked) readAccessibles(a);
    };
#endif
    a->app->setOsReducedMotion(!animations);
    // R-ACCESS-2: the OS's language (LANGUAGE, LC_ALL, LC_MESSAGES, LANG — GLib's order) — `language=auto` draws in it
    const gchar *const *langs = g_get_language_names();
    a->app->setOsLanguage(langs && langs[0] ? langs[0] : ""); // the OS's "reduce motion" (design rule §2.6); the app's own setting ORs in
    // R-VIDEO-1: a frame of the song's picture — one decoder for the window, one for the lane's thumbnails
    auto frameFrom = [](solaris_host::VideoReader &reader, std::string &opened, const std::string &file, double t, int bw, int bh,
                        arstro::solaris_ui::VideoImage &out) {
        std::string err;
        if (file != opened)
        {
            opened.clear();
            if (!reader.open(file, err)) return false;
            opened = file;
        }
        solaris_host::VideoFrame f;
        if (!reader.frame(t, bw, bh, f, err)) return false;
        out.width = f.width;
        out.height = f.height;
        out.time = f.time;
        out.rgba = std::move(f.rgba);
        return true;
    };
    a->app->onVideoFrame = [a, frameFrom](const std::string &file, double t, int bw, int bh, arstro::solaris_ui::VideoImage &out) {
        return frameFrom(a->video, a->videoFile, file, t, bw, bh, out);
    };
    a->app->onVideoThumb = [a, frameFrom](const std::string &file, double t, int bw, int bh, arstro::solaris_ui::VideoImage &out) {
        return frameFrom(a->thumbs, a->thumbFile, file, t, bw, bh, out);
    };
    a->app->onPickFile = [a](const std::string &title, std::function<void(const std::string &)> done) { // R-COLLECT-1: Locate…
        const std::string p = pick(a, GTK_FILE_CHOOSER_ACTION_OPEN, title.c_str(), "_Open", false, std::string());
        if (!p.empty()) done(p);
    };
    a->app->onPickDirectory = [a](const std::string &title, std::function<void(const std::string &)> done) { // … Search a Folder…
        const std::string p = pick(a, GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, title.c_str(), "_Search", false, std::string());
        if (!p.empty()) done(p);
    };
    a->app->onPickFolder = [a](std::function<void(const std::string &)> done) {
        const std::string p = pick(a, GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER, "Add a sample folder", "_Add", false, std::string());
        if (!p.empty()) done(p);
    };

    a->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(a->window), "Solaris");
    // R-LIVE-7: never larger than the screen it opens on
    GdkRectangle screen{0, 0, kW, kH};
    if (GdkDisplay *d = gdk_display_get_default())
        if (GdkMonitor *m = gdk_display_get_primary_monitor(d) ? gdk_display_get_primary_monitor(d) : gdk_display_get_monitor(d, 0)) gdk_monitor_get_workarea(m, &screen);
    gtk_window_set_default_size(GTK_WINDOW(a->window), std::min<int>(kW, screen.width), std::min<int>(kH, screen.height));
    if (screen.width < kW || screen.height < kH) gtk_window_maximize(GTK_WINDOW(a->window));
    g_signal_connect(a->window, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
    // R-FAM-2: the close button asks the App — it quits at once with nothing unsaved, else raises the unsaved dialog and
    // quits only on Save (after saving) or Don't save. TRUE: GTK does not destroy the window itself.
    a->app->onQuit = [a] { gtk_widget_destroy(a->window); };
    g_signal_connect(a->window, "delete-event", G_CALLBACK(+[](GtkWidget *, GdkEvent *, gpointer user) -> gboolean {
                         auto *h = static_cast<Host *>(user);
                         h->app->requestQuit();
                         if (h->area) gtk_widget_queue_draw(h->area);
                         return TRUE;
                     }), a);
#ifdef SOLARIS_HAVE_ATK
    a->area = GTK_WIDGET(g_object_new(solaris_area_get_type(), nullptr));
    g_object_set_data(G_OBJECT(a->area), "solaris-host", a); // before anything asks for its accessible
#else
    a->area = gtk_drawing_area_new();
#endif
    gtk_widget_set_size_request(a->area, (int)App::minWidth(), (int)App::minHeight());
    gtk_widget_set_can_focus(a->area, TRUE);
    gtk_widget_add_events(a->area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK | GDK_KEY_PRESS_MASK |
                                       GDK_SCROLL_MASK | GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(a->area, "draw", G_CALLBACK(onDraw), a);
    g_signal_connect(a->area, "button-press-event", G_CALLBACK(onButton), a);
    g_signal_connect(a->area, "button-release-event", G_CALLBACK(onButton), a);
    g_signal_connect(a->area, "motion-notify-event", G_CALLBACK(onMotion), a);
    g_signal_connect(a->area, "scroll-event", G_CALLBACK(onScroll), a);
    g_signal_connect(a->area, "size-allocate", G_CALLBACK(onSizeAllocate), a);
    g_signal_connect(a->area, "key-press-event", G_CALLBACK(onKey), a);
    // R-BROWSE-5: files dragged in from the file manager — where they are let go is where their clips land
    gtk_drag_dest_set(a->area, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(a->area);
    g_signal_connect(a->area, "drag-data-received",
                     G_CALLBACK(+[](GtkWidget *w, GdkDragContext *ctx, gint x, gint y, GtkSelectionData *data, guint, guint time, gpointer user) {
                         auto *h = static_cast<Host *>(user);
                         std::vector<std::string> paths;
                         if (gchar **uris = gtk_selection_data_get_uris(data))
                         {
                             for (gchar **u = uris; *u; ++u)
                                 if (gchar *f = g_filename_from_uri(*u, nullptr, nullptr)) { paths.emplace_back(f); g_free(f); }
                             g_strfreev(uris);
                         }
                         const int n = h->app->dropFiles(paths, x, y);
                         gtk_drag_finish(ctx, n > 0, FALSE, time);
                         gtk_widget_queue_draw(w);
                     }), a);
    gtk_container_add(GTK_CONTAINER(a->window), a->area);

    std::string song, controlPath; // solaris [--control <socket>] [--live] [song.slp]
    bool live = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--control" && i + 1 < argc) controlPath = argv[++i];
        else if (arg.rfind("--control=", 0) == 0) controlPath = arg.substr(10);
        else if (arg == "--live") live = true;
        else if (song.empty()) song = arg;
    }
    if (!song.empty())
    {
        std::string err;
        if (!a->svc.dispatchText("project open \"" + song + "\"", err)) g_printerr("solaris: %s\n", err.c_str());
        else if (live)
        {
            a->app->setLive(true);
            // a small screen on a stand: a title bar would take a tenth of it (Edit, then File, still leaves)
            if (screen.height <= 600) gtk_window_fullscreen(GTK_WINDOW(a->window));
        }
    }
#ifdef SOLARIS_HAVE_AGENT
    // R-AGENT-3: the user's own agent. Its tools reach THIS song over the control socket, so a window
    // started without --control opens one the first time an agent is started (cosmo does the same).
    solaris_host::installAgent(a->svc, [a]() -> std::string {
        if (!a->control)
        {
            const char *rt = g_getenv("XDG_RUNTIME_DIR");
            const std::string path = std::string(rt && *rt ? rt : "/tmp") + "/solaris-" + std::to_string((long)getpid()) + ".sock";
            auto server = std::make_unique<solaris_host::ControlServer>(a->svc);
            std::string err;
            if (!server->open(path, err)) { g_printerr("solaris: the agent's control socket: %s\n", err.c_str()); return std::string(); }
            a->control = std::move(server);
            g_timeout_add(16, onControl, a);
        }
        return a->control->isOpen() ? a->control->path() : std::string();
    });
#endif
    if (!controlPath.empty())
    {
        // after the song opened, so a client that attaches at once sees every later event
        a->control = std::make_unique<solaris_host::ControlServer>(a->svc);
        std::string err;
        if (!a->control->open(controlPath, err)) g_printerr("solaris: %s\n", err.c_str()); // the window still runs
        else g_timeout_add(16, onControl, a);
    }
    a->startUs = g_get_monotonic_time();
    gtk_widget_add_tick_callback(a->area, onTick, a, nullptr);
    // R-SPLASH-1: the logo's opening splash first, then the window. Skipped when the app was
    // launched to DO something — a song on the command line, a control socket (a script driving
    // the window must not wait two seconds) — and when SOLARIS_NO_SPLASH is set.
    auto showMain = [a] { gtk_widget_show_all(a->window); gtk_widget_grab_focus(a->area); };
    if (argc > 1 || g_getenv("SOLARIS_NO_SPLASH")) showMain();
    else arstro::cosmo_v2::runSplash(arstro::cosmo_v2::SplashScreen::solarisBrand(), 1.0, showMain);
    gtk_main();
    return 0;
}
