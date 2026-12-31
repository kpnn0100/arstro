/*
 *  synos-net — BusBackend: NetworkManager and BlueZ, over the system bus (R-NET-1..9).
 *
 *  One thread owns the connection. A signal from either service only says "look again": a moment later the
 *  whole state is read in two calls (both are ObjectManagers), so nothing here can drift from the truth.
 *  Connecting and pairing take long and are asynchronous, since the pairing questions arrive meanwhile.
 *
 *  A pairing agent is registered but never as the default one: it answers for what is paired from here, and
 *  leaves every other request to whoever takes care of it (Arstro Remote pairs phones by itself).
 */
#include "Backend.h"
#include <algorithm>
#include <gio/gio.h>
#include <map>
#include <thread>

namespace arstro
{
namespace net
{
    namespace
    {
        constexpr const char *kNm = "org.freedesktop.NetworkManager", *kNmPath = "/org/freedesktop/NetworkManager";
        constexpr const char *kDevice = "org.freedesktop.NetworkManager.Device", *kWireless = "org.freedesktop.NetworkManager.Device.Wireless";
        constexpr const char *kAp = "org.freedesktop.NetworkManager.AccessPoint", *kSaved = "org.freedesktop.NetworkManager.Settings.Connection";
        constexpr const char *kBluez = "org.bluez", *kAdapter = "org.bluez.Adapter1", *kPeer = "org.bluez.Device1";
        constexpr const char *kAgentPath = "/arstro/synos/net/agent";
        constexpr const char *kMidiUuid = "03b80e5a-ede8-4b33-a751-6ce34ec4c700";
        constexpr int kQuick = 5000, kConnectMs = 45000, kPairMs = 60000, kScanMs = 30000;

        /** An owned GVariant. */
        struct Var
        {
            GVariant *v = nullptr;
            Var() = default;
            explicit Var(GVariant *x) : v(x) {}
            Var(const Var &o) : v(o.v ? g_variant_ref(o.v) : nullptr) {}
            Var(Var &&o) noexcept : v(o.v) { o.v = nullptr; }
            Var &operator=(Var o) { std::swap(v, o.v); return *this; }
            ~Var() { if (v) g_variant_unref(v); }
            explicit operator bool() const { return v != nullptr; }
            bool is(const char *type) const { return v && g_variant_is_of_type(v, G_VARIANT_TYPE(type)); }
            std::string text() const { return is("s") || is("o") ? g_variant_get_string(v, nullptr) : ""; }
            bool flag() const { return is("b") && g_variant_get_boolean(v); }
            uint32_t number() const { return is("u") ? g_variant_get_uint32(v) : is("y") ? g_variant_get_byte(v) : is("i") ? (uint32_t)g_variant_get_int32(v) : 0; }
            int64_t big() const { return is("x") ? g_variant_get_int64(v) : 0; }
            std::string bytes() const
            {
                if (!is("ay")) return "";
                gsize n = 0;
                const void *p = g_variant_get_fixed_array(v, &n, 1);
                return std::string((const char *)p, n);
            }
        };
        using Props = std::map<std::string, Var>;
        using Object = std::map<std::string, Props>;      // by interface
        using Objects = std::map<std::string, Object>;    // by path

        Props readProps(GVariant *dict)
        {
            Props out;
            GVariantIter i;
            const char *key;
            GVariant *value;
            g_variant_iter_init(&i, dict);
            while (g_variant_iter_next(&i, "{&sv}", &key, &value)) out[key] = Var(value);
            return out;
        }
        /** a{sa{sv}} */
        Object readObject(GVariant *dict)
        {
            Object out;
            GVariantIter i;
            const char *name;
            GVariant *props;
            g_variant_iter_init(&i, dict);
            while (g_variant_iter_next(&i, "{&s@a{sv}}", &name, &props)) { out[name] = readProps(props); g_variant_unref(props); }
            return out;
        }
        Var at(const Object &o, const char *iface, const char *key)
        {
            const auto i = o.find(iface);
            if (i == o.end()) return {};
            const auto k = i->second.find(key);
            return k == i->second.end() ? Var{} : k->second;
        }
        std::string shown(const std::string &bytes) { gchar *u = g_utf8_make_valid(bytes.c_str(), -1); std::string s = u; g_free(u); return s; }

        std::string kindOf(const Object &o)
        {
            const Var ids = at(o, kPeer, "UUIDs");
            if (ids.is("as"))
            {
                GVariantIter i;
                const char *u;
                g_variant_iter_init(&i, ids.v);
                while (g_variant_iter_next(&i, "&s", &u)) if (g_ascii_strcasecmp(u, kMidiUuid) == 0) return "MIDI";
            }
            const std::string icon = at(o, kPeer, "Icon").text();
            if (icon.compare(0, 5, "audio") == 0) return "Audio";
            if (icon == "input-keyboard") return "Keyboard";
            if (icon == "input-mouse" || icon == "input-tablet") return "Pointer";
            if (icon == "input-gaming") return "Game controller";
            if (icon == "phone") return "Phone";
            if (icon == "computer") return "Computer";
            return "";
        }

        const char *kAgentXml =
            "<node><interface name='org.bluez.Agent1'><method name='Release'/>"
            "<method name='RequestPinCode'><arg type='o' direction='in'/><arg type='s' direction='out'/></method>"
            "<method name='DisplayPinCode'><arg type='o' direction='in'/><arg type='s' direction='in'/></method>"
            "<method name='RequestPasskey'><arg type='o' direction='in'/><arg type='u' direction='out'/></method>"
            "<method name='DisplayPasskey'><arg type='o' direction='in'/><arg type='u' direction='in'/><arg type='q' direction='in'/></method>"
            "<method name='RequestConfirmation'><arg type='o' direction='in'/><arg type='u' direction='in'/></method>"
            "<method name='RequestAuthorization'><arg type='o' direction='in'/></method>"
            "<method name='AuthorizeService'><arg type='o' direction='in'/><arg type='s' direction='in'/></method>"
            "<method name='Cancel'/></interface></node>";

        class BusBackend : public Backend
        {
        public:
            ~BusBackend() override { stop(); }

            void start() override
            {
                mContext = g_main_context_new();
                mLoop = g_main_loop_new(mContext, FALSE);
                mThread = std::thread([this] { run(); });
            }
            void stop() override
            {
                if (!mThread.joinable()) return;
                onLoop([this] { g_main_loop_quit(mLoop); });
                mThread.join();
                g_main_loop_unref(mLoop);
                g_main_context_unref(mContext);
            }
            void ask(const Ask &a) override { onLoop([this, a] { act(a); }); }

        private:
            using Fn = std::function<void()>;
            using Answer = std::function<void(GVariant *, const GError *)>;

            // ── the loop ────────────────────────────────────────────────────────────────────
            static gboolean once(gpointer p) { (*static_cast<Fn *>(p))(); return G_SOURCE_REMOVE; }
            static void drop(gpointer p) { delete static_cast<Fn *>(p); }
            void onLoop(Fn fn)
            {
                GSource *s = g_idle_source_new();
                g_source_set_priority(s, G_PRIORITY_DEFAULT);
                g_source_set_callback(s, once, new Fn(std::move(fn)), drop);
                g_source_attach(s, mContext);
                g_source_unref(s);
            }
            GSource *after(int ms, Fn fn)
            {
                GSource *s = g_timeout_source_new((guint)ms);
                g_source_set_callback(s, once, new Fn(std::move(fn)), drop);
                g_source_attach(s, mContext);
                return s;
            }
            static void cancel(GSource *&s)
            {
                if (!s) return;
                g_source_destroy(s);
                g_source_unref(s);
                s = nullptr;
            }

            void run()
            {
                g_main_context_push_thread_default(mContext);
                open();
                g_main_loop_run(mLoop);
                if (mBus)
                {
                    if (mAgentId) g_dbus_connection_unregister_object(mBus, mAgentId);
                    g_dbus_connection_close_sync(mBus, nullptr, nullptr);
                    g_object_unref(mBus);
                }
                for (GSource **s : {&mLook, &mScanEnd, &mWaiting.timer, &mAgain}) cancel(*s);
                g_main_context_pop_thread_default(mContext);
            }
            void open()
            {
                GError *e = nullptr;
                gchar *address = g_dbus_address_get_for_bus_sync(G_BUS_TYPE_SYSTEM, nullptr, nullptr);
                // A connection of its own, not the shared one: it is closed with this object.
                mBus = address ? g_dbus_connection_new_for_address_sync(address, (GDBusConnectionFlags)(G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT | G_DBUS_CONNECTION_FLAGS_MESSAGE_BUS_CONNECTION), nullptr, nullptr, &e) : nullptr;
                g_free(address);
                if (!mBus)
                {
                    Tell t;
                    t.state.wifiReason = t.state.btReason = std::string("The system bus does not answer") + (e ? std::string(": ") + e->message : "") + ".";
                    g_clear_error(&e);
                    tell(t);
                    mAgain = after(5000, [this] { open(); });
                    return;
                }
                g_dbus_connection_set_exit_on_close(mBus, FALSE);
                for (const char *name : {kNm, kBluez})
                    g_dbus_connection_signal_subscribe(mBus, name, nullptr, nullptr, nullptr, nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
                                                       [](GDBusConnection *, const gchar *, const gchar *path, const gchar *iface, const gchar *signal, GVariant *args, gpointer me) {
                                                           static_cast<BusBackend *>(me)->signal(path, iface, signal, args);
                                                       }, this, nullptr);
                g_dbus_connection_signal_subscribe(mBus, "org.freedesktop.DBus", "org.freedesktop.DBus", "NameOwnerChanged", "/org/freedesktop/DBus", nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
                                                   [](GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *, GVariant *args, gpointer me) {
                                                       const char *name, *old, *now;
                                                       g_variant_get(args, "(&s&s&s)", &name, &old, &now);
                                                       if (std::string(name) == kBluez && *now) static_cast<BusBackend *>(me)->agent();
                                                       if (std::string(name) == kBluez || std::string(name) == kNm) static_cast<BusBackend *>(me)->soon(200);
                                                   }, this, nullptr);
                static const GDBusInterfaceVTable table = {
                    [](GDBusConnection *, const gchar *, const gchar *, const gchar *, const gchar *method, GVariant *args, GDBusMethodInvocation *call, gpointer me) {
                        static_cast<BusBackend *>(me)->asked(method, args, call);
                    }, nullptr, nullptr, {nullptr}};
                GDBusNodeInfo *node = g_dbus_node_info_new_for_xml(kAgentXml, nullptr);
                mAgentId = g_dbus_connection_register_object(mBus, kAgentPath, node->interfaces[0], &table, this, nullptr, nullptr);
                g_dbus_node_info_unref(node);
                agent();
                look();
            }
            /** BlueZ asks the agent of the program that pairs. This one is never made the default. */
            void agent() { call(kBluez, "/org/bluez", "org.bluez.AgentManager1", "RegisterAgent", g_variant_new("(os)", kAgentPath, "KeyboardDisplay"), kQuick, nullptr); }

            // ── calls ───────────────────────────────────────────────────────────────────────
            void call(const char *name, const std::string &path, const char *iface, const char *method, GVariant *args, int ms, Answer answer)
            {
                auto *keep = new Answer(std::move(answer));
                g_dbus_connection_call(mBus, name, path.c_str(), iface, method, args, nullptr, G_DBUS_CALL_FLAGS_NONE, ms, nullptr,
                                       [](GObject *bus, GAsyncResult *res, gpointer p) {
                                           auto *fn = static_cast<Answer *>(p);
                                           GError *e = nullptr;
                                           GVariant *v = g_dbus_connection_call_finish((GDBusConnection *)bus, res, &e);
                                           if (*fn) (*fn)(v, e);
                                           if (v) g_variant_unref(v);
                                           g_clear_error(&e);
                                           delete fn;
                                       }, keep);
            }
            GVariant *wait(const char *name, const std::string &path, const char *iface, const char *method, GVariant *args, std::string &error)
            {
                GError *e = nullptr;
                GVariant *v = g_dbus_connection_call_sync(mBus, name, path.c_str(), iface, method, args, nullptr, G_DBUS_CALL_FLAGS_NONE, 3000, nullptr, &e);
                if (e) error = words(e);
                g_clear_error(&e);
                return v;
            }
            void setProperty(const char *name, const std::string &path, const char *iface, const char *key, GVariant *value, Answer answer)
            {
                call(name, path, "org.freedesktop.DBus.Properties", "Set", g_variant_new("(ssv)", iface, key, value), kQuick, std::move(answer));
            }
            /** What went wrong, for a person. */
            static std::string words(const GError *e)
            {
                gchar *remote = g_dbus_error_get_remote_error(e);
                const std::string name = remote ? remote : "";
                g_free(remote);
                GError *copy = g_error_copy(e);
                g_dbus_error_strip_remote_error(copy);
                const std::string text = copy->message;
                g_error_free(copy);
                const auto has = [&](const char *w) { return name.find(w) != std::string::npos || text.find(w) != std::string::npos; };
                if (has("ServiceUnknown") || has("NameHasNoOwner")) return "The system service is not running.";
                if (has("AuthenticationFailed") || has("AuthenticationRejected")) return "The device refused: the code was not the same.";
                if (has("AuthenticationCanceled")) return "Pairing was cancelled.";
                if (has("AuthenticationTimeout")) return "The device did not answer in time.";
                if (has("ConnectionAttemptFailed") || has("page-timeout") || has("host-down") || has("Host is down")) return "The device does not answer. Is it switched on?";
                if (has("profile-unavailable") || has("Protocol not available")) return "This machine has no program for what the device does (sound needs PipeWire or PulseAudio with Bluetooth).";
                if (has("org.bluez.Error.Blocked") || has("rfkill")) return "The radio is blocked by a switch or by the system (rfkill).";
                if (has("InProgress")) return "It is busy with the last request.";
                if (has("PermissionDenied") || has("NotAuthorized") || has("Not authorized") || has("AccessDenied")) return "This user may not change it.";
                if (has("Timeout") || has("timed out") || g_error_matches(e, G_IO_ERROR, G_IO_ERROR_TIMED_OUT)) return "It did not answer in time.";
                return text;
            }

            // ── looking ─────────────────────────────────────────────────────────────────────
            void soon(int ms)
            {
                if (mLook) return;
                mLook = after(ms, [this] { g_source_unref(mLook); mLook = nullptr; look(); });
            }
            static bool objects(GVariant *reply, Objects &out)
            {
                if (!reply || !g_variant_is_of_type(reply, G_VARIANT_TYPE("(a{oa{sa{sv}}})"))) return false;
                GVariant *dict = g_variant_get_child_value(reply, 0);
                GVariantIter i;
                const char *path;
                GVariant *ifaces;
                g_variant_iter_init(&i, dict);
                while (g_variant_iter_next(&i, "{&o@a{sa{sv}}}", &path, &ifaces)) { out[path] = readObject(ifaces); g_variant_unref(ifaces); }
                g_variant_unref(dict);
                return true;
            }
            void look()
            {
                Tell t;
                lookWifi(t.state);
                lookBluetooth(t.state);
                tell(t);
            }
            void lookWifi(Snapshot &s)
            {
                Objects all;
                std::string error;
                GVariant *v = wait(kNm, "/org/freedesktop", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", nullptr, error);
                const bool good = objects(v, all);
                if (v) g_variant_unref(v);
                mWifiDevice.clear();
                mAps.clear();
                if (!good) { s.wifiReason = "NetworkManager is not running, so synos cannot manage Wi-Fi."; return; }
                for (const auto &o : all)
                    if (o.second.count(kWireless) && mWifiDevice.empty() && at(o.second, kDevice, "Managed").flag()) mWifiDevice = o.first;
                if (mWifiDevice.empty()) { s.wifiReason = "This machine has no Wi-Fi radio."; return; }
                const Object &manager = all[kNmPath], &dev = all[mWifiDevice];
                s.wifi = at(manager, kNm, "WirelessEnabled").flag();

                // Which networks are known: their profiles, read once and again when one changes.
                std::map<std::string, std::string> saved;
                for (const auto &o : all)
                {
                    if (!o.second.count(kSaved)) continue;
                    auto k = mProfiles.find(o.first);
                    if (k == mProfiles.end())
                    {
                        std::string ssid, ignored;
                        GVariant *r = wait(kNm, o.first, kSaved, "GetSettings", nullptr, ignored);
                        if (r)
                        {
                            GVariant *d = g_variant_get_child_value(r, 0);
                            const Object p = readObject(d);
                            if (at(p, "802-11-wireless", "mode").text() != "ap") ssid = at(p, "802-11-wireless", "ssid").bytes();
                            g_variant_unref(d);
                            g_variant_unref(r);
                        }
                        k = mProfiles.emplace(o.first, ssid).first;
                    }
                    if (!k->second.empty()) saved[k->second] = o.first;
                }
                for (auto k = mProfiles.begin(); k != mProfiles.end();) k = all.count(k->first) ? std::next(k) : mProfiles.erase(k);

                const uint32_t state = at(dev, kDevice, "State").number();
                mActive = at(dev, kDevice, "ActiveConnection").text();
                mActiveProfile = all.count(mActive) ? at(all[mActive], "org.freedesktop.NetworkManager.Connection.Active", "Connection").text() : "";
                const std::string here = at(dev, kWireless, "ActiveAccessPoint").text();
                std::map<std::string, Network> best;
                for (const auto &o : all)
                {
                    if (!o.second.count(kAp) || !s.wifi) continue;
                    const std::string ssid = at(o.second, kAp, "Ssid").bytes();
                    if (ssid.empty() || ssid.find_first_not_of('\0') == std::string::npos) continue;
                    const std::string name = shown(ssid);
                    const uint32_t wpa = at(o.second, kAp, "WpaFlags").number() | at(o.second, kAp, "RsnFlags").number();
                    const int strength = (int)std::min(100u, at(o.second, kAp, "Strength").number());
                    Network &n = best[name];
                    n.name = name;
                    n.saved = n.saved || saved.count(ssid);
                    n.connected = n.connected || (o.first == here && state == 100);
                    if (strength < n.strength) continue;
                    n.strength = strength;
                    n.security = (wpa & 0x200) && !(wpa & 0x500) ? "enterprise" : (wpa & 0x500) || (at(o.second, kAp, "Flags").number() & 1) ? "password" : "none";
                    mAps[name] = {o.first, ssid, (wpa & 0x400) && !(wpa & 0x100) ? "sae" : "wpa-psk", saved.count(ssid) ? saved[ssid] : ""};
                }
                // The one it is connected to may have just dropped out of the scan's list.
                for (auto &n : best) s.networks.push_back(n.second);
                sortNetworks(s.networks);
                if (state == 100)
                {
                    const Var data = at(all[at(dev, kDevice, "Ip4Config").text()], "org.freedesktop.NetworkManager.IP4Config", "AddressData");
                    if (data.is("aa{sv}") && g_variant_n_children(data.v))
                    {
                        GVariant *first = g_variant_get_child_value(data.v, 0);
                        Props p = readProps(first);
                        s.address = p["address"].text();
                        g_variant_unref(first);
                    }
                }
                const int64_t last = at(dev, kWireless, "LastScan").big();
                if (mScanFrom != -2 && last != mScanFrom) mScanFrom = -2;  // a scan has ended since it was asked for
                mLastScan = last;
                s.wifiScanning = s.wifi && mScanFrom != -2;
            }
            void lookBluetooth(Snapshot &s)
            {
                Objects all;
                std::string error;
                GVariant *v = wait(kBluez, "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects", nullptr, error);
                const bool good = objects(v, all);
                if (v) g_variant_unref(v);
                mAdapter.clear();
                mPeers.clear();
                if (!good) { s.btReason = "BlueZ (the system's Bluetooth service) is not running."; return; }
                for (const auto &o : all)
                    if (o.second.count(kAdapter) && mAdapter.empty()) mAdapter = o.first;
                if (mAdapter.empty()) { s.btReason = "This machine has no Bluetooth radio."; return; }
                s.bt = at(all[mAdapter], kAdapter, "Powered").flag();
                s.btScanning = s.bt && mScanEnd;  // ours; another program's scan is its own business
                for (const auto &o : all)
                {
                    if (!s.bt || !o.second.count(kPeer) || at(o.second, kPeer, "Adapter").text() != mAdapter) continue;
                    Peer p;
                    p.id = at(o.second, kPeer, "Address").text();
                    p.paired = at(o.second, kPeer, "Paired").flag();
                    p.connected = at(o.second, kPeer, "Connected").flag();
                    p.name = shown(at(o.second, kPeer, "Name").text());
                    // Without a name it cannot be told from the neighbours' watches; without a signal it was here once.
                    if (!p.paired && !p.connected && (p.name.empty() || !at(o.second, kPeer, "RSSI"))) continue;
                    if (!at(o.second, kPeer, "Alias").text().empty()) p.name = shown(at(o.second, kPeer, "Alias").text());
                    if (p.name.empty()) p.name = p.id;
                    p.kind = kindOf(o.second);
                    mPeers[p.id] = o.first;
                    s.peers.push_back(p);
                }
                sortPeers(s.peers);
            }

            void signal(const std::string &path, const std::string &iface, const std::string &name, GVariant *args)
            {
                if (iface == kSaved && name == "Updated") mProfiles.erase(path);
                if (iface == kDevice && name == "StateChanged" && path == mWifiDevice && g_variant_is_of_type(args, G_VARIANT_TYPE("(uuu)")))
                {
                    guint32 now, old, why;
                    g_variant_get(args, "(uuu)", &now, &old, &why);
                    deviceState(now, why);
                }
                // Signal strengths change all the time; half a second is soon enough for them and still at once for an eye.
                soon(iface == "org.freedesktop.DBus.Properties" ? 400 : 150);
            }

            // ── doing ───────────────────────────────────────────────────────────────────────
            void done(const Ask &a, const std::string &error = "", bool password = false)
            {
                look();
                Tell t;
                t.what = Tell::What::Done;
                t.ask = a;
                t.ask.secret.clear();
                t.error = error;
                t.password = password;
                tell(t);
            }
            Answer simply(const Ask &a) { return [this, a](GVariant *, const GError *e) { done(a, e ? words(e) : ""); }; }

            void act(const Ask &a)
            {
                if (!mBus) { done(a, "The system bus does not answer."); return; }
                if (a.op == "wifi.power") setProperty(kNm, kNmPath, kNm, "WirelessEnabled", g_variant_new_boolean(a.on), simply(a));
                else if (a.op == "wifi.scan")
                {
                    GVariantBuilder none;
                    g_variant_builder_init(&none, G_VARIANT_TYPE("a{sv}"));
                    mScanFrom = mLastScan;
                    call(kNm, mWifiDevice, kWireless, "RequestScan", g_variant_new("(a{sv})", &none), kQuick, [this, a](GVariant *, const GError *e) {
                        // "too soon after the last one" is no news to a person: the list is fresh then.
                        if (e) mScanFrom = -2;
                        done(a);
                    });
                    GSource *end = after(15000, [this] { mScanFrom = -2; look(); });
                    g_source_unref(end);
                }
                else if (a.op == "wifi.connect") connectWifi(a);
                else if (a.op == "wifi.disconnect") call(kNm, mWifiDevice, kDevice, "Disconnect", nullptr, 15000, simply(a));
                else if (a.op == "wifi.forget") forget(a);
                else if (a.op == "bt.power") setProperty(kBluez, mAdapter, kAdapter, "Powered", g_variant_new_boolean(a.on), simply(a));
                else if (a.op == "bt.scan") scan(a);
                else if (a.op == "bt.answer") answer(a);
                else
                {
                    const auto p = mPeers.find(a.target);
                    if (p == mPeers.end()) { done(a, "This device is not in reach."); return; }
                    const std::string path = p->second;
                    if (a.op == "bt.pair") pair(a, path);
                    else if (a.op == "bt.connect") call(kBluez, path, kPeer, "Connect", nullptr, kPairMs, simply(a));
                    else if (a.op == "bt.disconnect") call(kBluez, path, kPeer, "Disconnect", nullptr, 15000, simply(a));
                    else if (a.op == "bt.remove") call(kBluez, mAdapter, kAdapter, "RemoveDevice", g_variant_new("(o)", path.c_str()), 15000, simply(a));
                }
            }

            // Wi-Fi: a new profile is made, tried, and kept only when it worked. The network that was
            // connected before is brought back when it did not, so a typing mistake does not cost the link.
            void connectWifi(const Ask &a)
            {
                const auto ap = mAps.find(a.target);
                if (ap == mAps.end() && !a.hidden) { done(a, "This network is not in reach any more."); return; }
                if (mWaiting.on) finishWifi("Another network was chosen.", false, false);
                const Ap x = ap == mAps.end() ? Ap{"/", a.target, "wpa-psk", ""} : ap->second;
                mWaiting = Waiting{};
                mWaiting.on = true;
                mWaiting.ask = a;
                mWaiting.before = mActiveProfile;
                mWaiting.timer = after(kConnectMs, [this] { finishWifi("The network did not answer in time.", false, true); });
                if (!x.profile.empty() && a.secret.empty())
                {
                    call(kNm, kNmPath, kNm, "ActivateConnection", g_variant_new("(ooo)", x.profile.c_str(), mWifiDevice.c_str(), x.path.c_str()), 15000, [this](GVariant *v, const GError *e) {
                        if (e) { finishWifi(words(e), false, true); return; }
                        const char *active;
                        g_variant_get(v, "(&o)", &active);
                        mWaiting.active = active;
                    });
                    return;
                }
                mWaiting.old = x.profile;
                GVariantBuilder con, part;
                g_variant_builder_init(&con, G_VARIANT_TYPE("a{sa{sv}}"));
                g_variant_builder_init(&part, G_VARIANT_TYPE("a{sv}"));
                g_variant_builder_add(&part, "{sv}", "id", g_variant_new_string(a.target.c_str()));
                g_variant_builder_add(&part, "{sv}", "type", g_variant_new_string("802-11-wireless"));
                g_variant_builder_add(&con, "{sa{sv}}", "connection", &part);
                g_variant_builder_init(&part, G_VARIANT_TYPE("a{sv}"));
                g_variant_builder_add(&part, "{sv}", "ssid", g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, x.ssid.data(), x.ssid.size(), 1));
                if (a.hidden) g_variant_builder_add(&part, "{sv}", "hidden", g_variant_new_boolean(TRUE));
                g_variant_builder_add(&con, "{sa{sv}}", "802-11-wireless", &part);
                if (!a.secret.empty())
                {
                    g_variant_builder_init(&part, G_VARIANT_TYPE("a{sv}"));
                    g_variant_builder_add(&part, "{sv}", "key-mgmt", g_variant_new_string(x.keys.c_str()));
                    g_variant_builder_add(&part, "{sv}", "psk", g_variant_new_string(a.secret.c_str()));
                    g_variant_builder_add(&con, "{sa{sv}}", "802-11-wireless-security", &part);
                }
                call(kNm, kNmPath, kNm, "AddAndActivateConnection", g_variant_new("(a{sa{sv}}oo)", &con, mWifiDevice.c_str(), x.path.c_str()), 15000, [this](GVariant *v, const GError *e) {
                    if (e) { finishWifi(words(e), false, true); return; }
                    const char *profile, *active;
                    g_variant_get(v, "(&o&o)", &profile, &active);
                    mWaiting.made = profile;
                    mWaiting.active = active;
                });
            }
            void deviceState(uint32_t state, uint32_t why)
            {
                if (!mWaiting.on) return;
                if (state == 40) mWaiting.begun = true;           // preparing: this is our attempt now
                if (!mWaiting.begun) return;
                if (state == 100) finishWifi("", false, false);
                // Asked for a new key after an attempt: the one it had was refused. Whoever else may be asked for
                // another (a desktop's applet) is behind synos and cannot be seen.
                else if (state == 60 && (why == 7 || why == 8)) finishWifi("The password is wrong.", true, true);
                else if (state == 120)
                    finishWifi(why == 7 || why == 8 || why == 9 || why == 10 ? "The password is wrong, or the network refused this device." : why == 11 ? "The network did not answer in time."
                               : why == 53 ? "There is no such network in reach." : why == 5 || (why >= 15 && why <= 17) ? "The network gave no address." : "The network did not let this device in.",
                               why >= 7 && why <= 10, true);
            }
            void finishWifi(const std::string &error, bool password, bool back)
            {
                if (!mWaiting.on) return;
                Waiting w = mWaiting;
                cancel(mWaiting.timer);
                mWaiting = Waiting{};
                if (error.empty() && !w.old.empty() && w.old != w.made) remove(w.old);  // the old password is of no use
                if (!error.empty() && !w.made.empty()) remove(w.made);
                if (back && !w.before.empty() && w.before != w.made)
                    call(kNm, kNmPath, kNm, "ActivateConnection", g_variant_new("(ooo)", w.before.c_str(), mWifiDevice.c_str(), "/"), 15000, nullptr);
                done(w.ask, error, password);
            }
            void remove(const std::string &profile) { call(kNm, profile, kSaved, "Delete", nullptr, 15000, nullptr); }
            void forget(const Ask &a)
            {
                const auto ap = mAps.find(a.target);
                std::string ssid = ap == mAps.end() ? a.target : ap->second.ssid;
                std::vector<std::string> all;
                for (const auto &p : mProfiles) if (p.second == ssid) all.push_back(p.first);
                if (all.empty()) { done(a, "It is not known here."); return; }
                for (size_t i = 0; i < all.size(); ++i) call(kNm, all[i], kSaved, "Delete", nullptr, 15000, i + 1 == all.size() ? simply(a) : Answer());
            }

            void scan(const Ask &a)
            {
                cancel(mScanEnd);
                if (!a.on) { call(kBluez, mAdapter, kAdapter, "StopDiscovery", nullptr, kQuick, [this, a](GVariant *, const GError *) { done(a); }); return; }
                mScanEnd = after(kScanMs, [this] {
                    g_source_unref(mScanEnd);
                    mScanEnd = nullptr;
                    call(kBluez, mAdapter, kAdapter, "StopDiscovery", nullptr, kQuick, nullptr);
                    look();
                });
                call(kBluez, mAdapter, kAdapter, "StartDiscovery", nullptr, kQuick, [this, a](GVariant *, const GError *e) {
                    const std::string why = e ? words(e) : "";
                    const bool already = why == "It is busy with the last request.";
                    if (e && !already) cancel(mScanEnd);
                    done(a, already ? "" : why);
                });
            }
            void pair(const Ask &a, const std::string &path)
            {
                call(kBluez, path, kPeer, "Pair", nullptr, kPairMs, [this, a, path](GVariant *, const GError *e) {
                    promptOver();
                    if (e) { done(a, words(e)); return; }
                    // Trusted: it may come back by itself when it is switched on.
                    setProperty(kBluez, path, kPeer, "Trusted", g_variant_new_boolean(TRUE), nullptr);
                    call(kBluez, path, kPeer, "Connect", nullptr, kPairMs, simply(a));
                });
            }

            // ── the questions of a device ───────────────────────────────────────────────────
            void promptOver()
            {
                if (mQuestion) { g_dbus_method_invocation_return_dbus_error(mQuestion, "org.bluez.Error.Canceled", "cancelled"); mQuestion = nullptr; }
                if (mPromptFor.empty()) return;
                mPromptFor.clear();
                Tell t;
                t.what = Tell::What::PromptOver;
                tell(t);
            }
            void prompt(const std::string &path, const std::string &kind, const std::string &code)
            {
                Tell t;
                t.what = Tell::What::Prompt;
                for (const auto &p : mPeers) if (p.second == path) t.id = p.first;
                std::string ignored;
                GVariant *v = wait(kBluez, path, "org.freedesktop.DBus.Properties", "Get", g_variant_new("(ss)", kPeer, "Alias"), ignored);
                if (v) { GVariant *in = nullptr; g_variant_get(v, "(v)", &in); t.name = shown(Var(in).text()); g_variant_unref(v); }
                if (t.id.empty()) t.id = path;
                if (t.name.empty()) t.name = t.id;
                t.kind = kind;
                t.code = code;
                mPromptFor = t.id;
                tell(t);
            }
            void asked(const std::string &method, GVariant *args, GDBusMethodInvocation *call)
            {
                const auto six = [](guint32 n) { char b[16]; std::snprintf(b, sizeof b, "%06u", n); return std::string(b); };
                const char *path = "";
                if (method == "Release" || method == "Cancel") { g_dbus_method_invocation_return_value(call, nullptr); promptOver(); return; }
                if (method == "AuthorizeService" || method == "RequestAuthorization") { g_dbus_method_invocation_return_value(call, nullptr); return; }  // it is being paired from here
                if (method == "DisplayPinCode" || method == "DisplayPasskey")
                {
                    std::string code;
                    if (method == "DisplayPinCode") { const char *pin; g_variant_get(args, "(&o&s)", &path, &pin); code = pin; }
                    else { guint32 key; guint16 typed; g_variant_get(args, "(&ouq)", &path, &key, &typed); code = six(key); }
                    prompt(path, "show", code);
                    g_dbus_method_invocation_return_value(call, nullptr);
                    return;
                }
                if (mQuestion) g_dbus_method_invocation_return_dbus_error(mQuestion, "org.bluez.Error.Canceled", "cancelled");
                mQuestion = call;
                mQuestionIs = method;
                if (method == "RequestConfirmation") { guint32 key; g_variant_get(args, "(&ou)", &path, &key); prompt(path, "confirm", six(key)); }
                else { g_variant_get(args, "(&o)", &path); prompt(path, "type", ""); }
            }
            void answer(const Ask &a)
            {
                GDBusMethodInvocation *q = mQuestion;
                mQuestion = nullptr;
                if (!q)
                {
                    // Nothing to answer, only a code on the screen: "no" ends the pairing.
                    const auto p = mPeers.find(mPromptFor);
                    if (!a.on && p != mPeers.end()) call(kBluez, p->second, kPeer, "CancelPairing", nullptr, kQuick, nullptr);
                }
                else if (!a.on) g_dbus_method_invocation_return_dbus_error(q, "org.bluez.Error.Rejected", "the user said no");
                else if (mQuestionIs == "RequestPinCode") g_dbus_method_invocation_return_value(q, g_variant_new("(s)", a.secret.c_str()));
                else if (mQuestionIs == "RequestPasskey") g_dbus_method_invocation_return_value(q, g_variant_new("(u)", (guint32)std::strtoul(a.secret.c_str(), nullptr, 10)));
                else g_dbus_method_invocation_return_value(q, nullptr);
                promptOver();
            }

            struct Ap { std::string path, ssid, keys, profile; };
            struct Waiting
            {
                bool on = false, begun = false;
                Ask ask;
                std::string made, old, before, active;
                GSource *timer = nullptr;
            };
            std::thread mThread;
            GMainContext *mContext = nullptr;
            GMainLoop *mLoop = nullptr;
            GDBusConnection *mBus = nullptr;
            GSource *mLook = nullptr, *mScanEnd = nullptr, *mAgain = nullptr;
            guint mAgentId = 0;
            std::string mWifiDevice, mActive, mActiveProfile, mAdapter;
            std::map<std::string, Ap> mAps;                  // by the name that is shown
            std::map<std::string, std::string> mProfiles;    // path → SSID, "" = not Wi-Fi
            std::map<std::string, std::string> mPeers;       // address → path
            Waiting mWaiting;
            int64_t mScanFrom = -2, mLastScan = -1;          // LastScan when a scan was asked for; -2: none runs
            GDBusMethodInvocation *mQuestion = nullptr;
            std::string mQuestionIs, mPromptFor;
        };
    }
    std::unique_ptr<Backend> makeBusBackend() { return std::make_unique<BusBackend>(); }
}
}
