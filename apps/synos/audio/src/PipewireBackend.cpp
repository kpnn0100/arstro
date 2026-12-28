#include "PipewireBackend.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <poll.h>
#include <pipewire/impl.h>
#include <pipewire/extensions/metadata.h>
#include <pipewire/extensions/profiler.h>
#include <spa/param/latency-utils.h>
#include <spa/param/profiler.h>
#include <spa/param/props.h>
#include <spa/pod/iter.h>
#include <spa/pod/parser.h>
#include <spa/utils/json.h>
#include <spa/utils/result.h>

namespace arstro
{
namespace audio
{
    static std::string value(const spa_dict *d, const char *key)
    {
        const char *v = d ? spa_dict_lookup(d, key) : nullptr;
        return v ? v : "";
    }
    static uint32_t number(const std::string &s) { return (uint32_t)std::strtoul(s.c_str(), nullptr, 10); }
    static bool contains(const std::string &s, const char *what) { return s.find(what) != std::string::npos; }

    // The tables of functions PipeWire calls. Built once; C++17 has no designated initialisers.
    template <class T, class F> static const T &table(F fill)
    {
        static const T t = [&] { T x{}; fill(x); return x; }();
        return t;
    }

    std::unique_ptr<Backend> makePipewireBackend() { return std::make_unique<PipewireBackend>(); }

    PipewireBackend::PipewireBackend() { mGraph.reason = "not connected yet"; }
    PipewireBackend::~PipewireBackend() { stop(); }

    // ── life ─────────────────────────────────────────────────────────────────────────────────

    void PipewireBackend::start(svc::Service &svc)
    {
        mSvc = &svc;
        pw_init(nullptr, nullptr);
        mLoop = pw_main_loop_new(nullptr);
        mContext = mLoop ? pw_context_new(pw_main_loop_get_loop(mLoop), nullptr, 0) : nullptr;
        if (!mContext)
        {
            mGraph.reason = std::string("libpipewire does not start: ") + std::strerror(errno);
            return;
        }
        // The words of the profiler's protocol are in this module; without it bind succeeds and nothing comes.
        mSpeaksProfiler = pw_context_load_module(mContext, PW_EXTENSION_MODULE_PROFILER, nullptr, nullptr) != nullptr;
        pw_loop *loop = pw_main_loop_get_loop(mLoop);
        pw_loop_enter(loop);
        // Everything is listed before the first client is answered, and before --once runs its line.
        if (connect()) wait(1000, [this] { return mReady || mLost; });
        svc.addFd(pw_loop_get_fd(loop), POLLIN, [this](short) { iterate(); });
        svc.every(1000, [this] {
            if (!mCore && connect()) iterate();
        });
    }

    void PipewireBackend::stop()
    {
        if (!mLoop) return;
        pw_loop *loop = pw_main_loop_get_loop(mLoop);
        if (mContext)
        {
            if (mCore && mUnsent && !mLost)
            {
                // Without a round trip the last request may die with the connection.
                mSync = pw_core_sync(mCore, PW_ID_CORE, 0);
                wait(500, [this] { return mLost || mSynced == mSync; });
            }
            if (mSvc) mSvc->removeFd(pw_loop_get_fd(loop));
            disconnect();
            pw_context_destroy(mContext);
            pw_loop_leave(loop);
        }
        pw_main_loop_destroy(mLoop);
        mContext = nullptr;
        mLoop = nullptr;  // no pw_deinit: in 0.3.48 it is not counted and ends the library for everybody
    }

    bool PipewireBackend::connect()
    {
        mCore = pw_context_connect(mContext, nullptr, 0);
        if (!mCore)
        {
            mGraph.reason = std::string("cannot connect to PipeWire: ") + std::strerror(errno) + "; trying every second";
            return false;
        }
        mLost = mReady = false;
        mRound = 0;
        mClock = Clock();
        mOutput.clear();
        mInput.clear();
        mGraph.reason = "PipeWire has not listed its graph yet";
        const auto &core = table<pw_core_events>([](pw_core_events &e) {
            e.version = PW_VERSION_CORE_EVENTS;
            e.done = onCoreDone;
            e.error = onCoreError;
        });
        const auto &registry = table<pw_registry_events>([](pw_registry_events &e) {
            e.version = PW_VERSION_REGISTRY_EVENTS;
            e.global = onGlobal;
            e.global_remove = onGlobalRemove;
        });
        pw_core_add_listener(mCore, &mCoreHook, &core, this);
        mRegistry = pw_core_get_registry(mCore, PW_VERSION_REGISTRY, 0);
        pw_registry_add_listener(mRegistry, &mRegistryHook, &registry, this);
        mSync = pw_core_sync(mCore, PW_ID_CORE, 0);
        return true;
    }

    void PipewireBackend::disconnect()
    {
        if (!mCore) return;
        for (auto &o : mObjects) unfollow(o.second);
        mObjects.clear();
        for (Creating &c : mCreating)
        {
            spa_hook_remove(&c.hook);
            pw_proxy_destroy(c.proxy);
        }
        mCreating.clear();
        mAsked.clear();
        mProfilerId = 0;
        spa_hook_remove(&mRegistryHook);
        pw_proxy_destroy((pw_proxy *)mRegistry);
        spa_hook_remove(&mCoreHook);
        pw_core_disconnect(mCore);
        mRegistry = nullptr;
        mCore = nullptr;
        mReady = false;
        const std::string reason = mGraph.reason;
        mGraph = Graph();
        mGraph.reason = reason;
    }

    void PipewireBackend::iterate()
    {
        pw_loop_iterate(pw_main_loop_get_loop(mLoop), 0);
        // Nothing below may run inside one of PipeWire's own callbacks.
        for (auto c = mCreating.begin(); c != mCreating.end();)
        {
            if (!c->dead) { ++c; continue; }
            spa_hook_remove(&c->hook);
            pw_proxy_destroy(c->proxy);
            c = mCreating.erase(c);
        }
        std::vector<std::pair<std::string, std::string>> failures;
        failures.swap(mFailures);
        for (const auto &f : failures) failed(f.first, f.second);
        if (mLost)
        {
            disconnect();
            mGraph.reason = "PipeWire went away (" + mLostWhy + "); trying every second";
            changed();
        }
        else if (mDirty && mReady)
        {
            mDirty = false;
            rebuild();
            changed();
        }
    }

    void PipewireBackend::wait(int ms, const std::function<bool()> &done)
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        pollfd p{pw_loop_get_fd(pw_main_loop_get_loop(mLoop)), POLLIN, 0};
        while (!done())
        {
            const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(until - std::chrono::steady_clock::now()).count();
            if (left <= 0) return;
            if (::poll(&p, 1, (int)left) > 0) iterate();
        }
    }

    void PipewireBackend::onCoreDone(void *data, uint32_t id, int seq)
    {
        auto *b = (PipewireBackend *)data;
        if (id != PW_ID_CORE || seq != b->mSync) return;
        b->mSynced = seq;
        if (b->mReady) return;
        // The first round lists the objects, the second brings what each of them says about itself.
        if (++b->mRound < 2) b->mSync = pw_core_sync(b->mCore, PW_ID_CORE, 0);
        else b->mReady = b->mDirty = true;
    }

    void PipewireBackend::onCoreError(void *data, uint32_t id, int seq, int res, const char *message)
    {
        auto *b = (PipewireBackend *)data;
        if (id == PW_ID_CORE && res == -EPIPE)
        {
            b->mLost = true;
            b->mLostWhy = message && *message ? message : spa_strerror(res);
            return;
        }
        const auto a = b->mAsked.find(seq & SPA_ASYNC_SEQ_MASK);
        if (a == b->mAsked.end()) return;
        b->mFailures.emplace_back(a->second, message ? message : spa_strerror(res));
        b->mAsked.erase(a);
    }

    // ── following objects ────────────────────────────────────────────────────────────────────

    void PipewireBackend::onGlobal(void *data, uint32_t id, uint32_t, const char *type, uint32_t, const spa_dict *props)
    {
        auto *b = (PipewireBackend *)data;
        const std::string t = type, mediaClass = value(props, PW_KEY_MEDIA_CLASS);
        Object o;
        o.owner = b;
        o.id = id;
        uint32_t version = 0;
        if (t == PW_TYPE_INTERFACE_Device && mediaClass == "Audio/Device")
        {
            o.kind = Kind::Device;
            version = PW_VERSION_DEVICE;
            o.device.name = value(props, PW_KEY_DEVICE_NAME);
            o.device.description = value(props, PW_KEY_DEVICE_DESCRIPTION);
        }
        else if (t == PW_TYPE_INTERFACE_Node && !contains(mediaClass, "Video") && !contains(mediaClass, "Midi"))
        {
            o.kind = Kind::Node;
            version = PW_VERSION_NODE;
            o.node.name = value(props, PW_KEY_NODE_NAME);
            o.node.description = value(props, PW_KEY_NODE_DESCRIPTION);
            o.node.mediaClass = mediaClass;
            o.node.device = number(value(props, PW_KEY_DEVICE_ID));
        }
        else if (t == PW_TYPE_INTERFACE_Port)
        {
            o.kind = Kind::Port;
            version = PW_VERSION_PORT;
            o.port.node = number(value(props, PW_KEY_NODE_ID));
            o.port.name = value(props, PW_KEY_PORT_NAME);
            o.port.channel = value(props, PW_KEY_AUDIO_CHANNEL);
            o.port.output = value(props, PW_KEY_PORT_DIRECTION) == "out";
            o.port.monitor = value(props, PW_KEY_PORT_MONITOR) == "true";
            o.audio = contains(value(props, PW_KEY_FORMAT_DSP), "audio");
            if (!o.audio) return;
        }
        else if (t == PW_TYPE_INTERFACE_Link)
        {
            o.kind = Kind::Link;
            version = PW_VERSION_LINK;
            o.link.output = number(value(props, PW_KEY_LINK_OUTPUT_PORT));
            o.link.input = number(value(props, PW_KEY_LINK_INPUT_PORT));
        }
        else if (t == PW_TYPE_INTERFACE_Metadata && (value(props, PW_KEY_METADATA_NAME) == "settings" || value(props, PW_KEY_METADATA_NAME) == "default"))
        {
            o.kind = value(props, PW_KEY_METADATA_NAME) == "settings" ? Kind::Settings : Kind::Defaults;
            version = PW_VERSION_METADATA;
        }
        else if (t == PW_TYPE_INTERFACE_Profiler && b->mSpeaksProfiler)
        {
            o.kind = Kind::Profiler;
            b->mProfilerId = id;
        }
        else return;

        o.device.id = o.node.id = o.port.id = o.link.id = id;
        o.device.birth = o.node.birth = o.port.birth = o.link.birth = ++b->mBirths;
        b->mDirty = true;
        Object &kept = b->mObjects[id] = std::move(o);
        if (kept.kind == Kind::Profiler) b->bindProfiler();
        else b->follow(kept, type, version);
    }

    void PipewireBackend::follow(Object &o, const char *type, uint32_t version)
    {
        o.proxy = (pw_proxy *)pw_registry_bind(mRegistry, o.id, type, version, 0);
        if (!o.proxy) return;
        switch (o.kind)
        {
        case Kind::Device:
        {
            pw_device_add_listener((pw_device *)o.proxy, &o.hook, &table<pw_device_events>([](pw_device_events &e) {
                e.version = PW_VERSION_DEVICE_EVENTS;
                e.info = onDeviceInfo;
                e.param = onDeviceParam;
            }), &o);
            uint32_t ids[] = {SPA_PARAM_EnumProfile, SPA_PARAM_Profile, SPA_PARAM_Route};
            pw_device_subscribe_params((pw_device *)o.proxy, ids, 3);
            break;
        }
        case Kind::Node:
        {
            pw_node_add_listener((pw_node *)o.proxy, &o.hook, &table<pw_node_events>([](pw_node_events &e) {
                e.version = PW_VERSION_NODE_EVENTS;
                e.info = onNodeInfo;
                e.param = onNodeParam;
            }), &o);
            uint32_t ids[] = {SPA_PARAM_Props};
            pw_node_subscribe_params((pw_node *)o.proxy, ids, 1);
            break;
        }
        case Kind::Port:
        {
            pw_port_add_listener((pw_port *)o.proxy, &o.hook, &table<pw_port_events>([](pw_port_events &e) {
                e.version = PW_VERSION_PORT_EVENTS;
                e.param = onPortParam;
            }), &o);
            uint32_t ids[] = {SPA_PARAM_Latency};
            pw_port_subscribe_params((pw_port *)o.proxy, ids, 1);
            break;
        }
        case Kind::Link:
            pw_link_add_listener((pw_link *)o.proxy, &o.hook, &table<pw_link_events>([](pw_link_events &e) {
                e.version = PW_VERSION_LINK_EVENTS;
                e.info = onLinkInfo;
            }), &o);
            break;
        case Kind::Settings:
        case Kind::Defaults:
            pw_metadata_add_listener((pw_metadata *)o.proxy, &o.hook, &table<pw_metadata_events>([](pw_metadata_events &e) {
                e.version = PW_VERSION_METADATA_EVENTS;
                e.property = onProperty;
            }), &o);
            break;
        case Kind::Profiler:
            pw_profiler_add_listener((pw_profiler *)o.proxy, &o.hook, &table<pw_profiler_events>([](pw_profiler_events &e) {
                e.version = PW_VERSION_PROFILER_EVENTS;
                e.profile = onProfile;
            }), &o);
            break;
        }
    }
    void PipewireBackend::unfollow(Object &o)
    {
        if (!o.proxy) return;
        spa_hook_remove(&o.hook);
        pw_proxy_destroy(o.proxy);
        o.proxy = nullptr;
    }

    void PipewireBackend::onGlobalRemove(void *data, uint32_t id)
    {
        auto *b = (PipewireBackend *)data;
        const auto o = b->mObjects.find(id);
        if (o == b->mObjects.end()) return;
        if (o->second.kind == Kind::Defaults) { b->mOutput.clear(); b->mInput.clear(); }
        if (id == b->mProfilerId) b->mProfilerId = 0;
        b->unfollow(o->second);
        b->mObjects.erase(o);
        b->mDirty = true;
    }

    PipewireBackend::Object *PipewireBackend::object(Kind kind, uint32_t id)
    {
        for (auto &o : mObjects)
            if (o.second.kind == kind && (!id || o.first == id)) return &o.second;
        return nullptr;
    }

    void PipewireBackend::onDeviceInfo(void *data, const pw_device_info *info)
    {
        auto *o = (Object *)data;
        if (!(info->change_mask & PW_DEVICE_CHANGE_MASK_PROPS)) return;
        o->device.name = value(info->props, PW_KEY_DEVICE_NAME);
        o->device.description = value(info->props, PW_KEY_DEVICE_DESCRIPTION);
        o->owner->mDirty = true;
    }
    void PipewireBackend::onDeviceParam(void *data, int, uint32_t id, uint32_t, uint32_t, const spa_pod *param)
    {
        auto *o = (Object *)data;
        int index = -1, device = -1;
        const char *name = nullptr, *description = nullptr;
        uint32_t available = SPA_PARAM_AVAILABILITY_unknown;
        if (id == SPA_PARAM_EnumProfile || id == SPA_PARAM_Profile)
        {
            if (spa_pod_parse_object(param, SPA_TYPE_OBJECT_ParamProfile, nullptr,
                                     SPA_PARAM_PROFILE_index, SPA_POD_Int(&index),
                                     SPA_PARAM_PROFILE_name, SPA_POD_OPT_String(&name),
                                     SPA_PARAM_PROFILE_description, SPA_POD_OPT_String(&description),
                                     SPA_PARAM_PROFILE_available, SPA_POD_OPT_Id(&available)) < 0) return;
            if (id == SPA_PARAM_Profile) o->device.profile = index;
            else o->profiles[index] = {index, name ? name : std::to_string(index), description ? description : "", available != SPA_PARAM_AVAILABILITY_no};
        }
        else if (id == SPA_PARAM_Route)
        {
            if (spa_pod_parse_object(param, SPA_TYPE_OBJECT_ParamRoute, nullptr,
                                     SPA_PARAM_ROUTE_index, SPA_POD_Int(&index),
                                     SPA_PARAM_ROUTE_device, SPA_POD_Int(&device)) < 0) return;
            o->routes[device] = index;
        }
        o->owner->mDirty = true;
    }

    void PipewireBackend::onNodeInfo(void *data, const pw_node_info *info)
    {
        auto *o = (Object *)data;
        if (info->change_mask & PW_NODE_CHANGE_MASK_PROPS)
        {
            o->node.name = value(info->props, PW_KEY_NODE_NAME);
            o->node.description = value(info->props, PW_KEY_NODE_DESCRIPTION);
            o->node.mediaClass = value(info->props, PW_KEY_MEDIA_CLASS);
            o->node.device = number(value(info->props, PW_KEY_DEVICE_ID));
            o->node.linkGroup = value(info->props, PW_KEY_NODE_LINK_GROUP);
            const std::string d = value(info->props, "card.profile.device");
            o->profileDevice = d.empty() ? -1 : (int)number(d);
        }
        if (info->change_mask & PW_NODE_CHANGE_MASK_STATE)
        {
            o->node.state = pw_node_state_as_string(info->state);
            o->node.error = info->error ? info->error : "";
        }
        o->owner->mDirty = true;
    }
    void PipewireBackend::onNodeParam(void *data, int, uint32_t id, uint32_t, uint32_t, const spa_pod *param)
    {
        auto *o = (Object *)data;
        if (id != SPA_PARAM_Props || !param || !spa_pod_is_object(param)) return;
        const auto *object = (const spa_pod_object *)param;
        const spa_pod_prop *p;
        SPA_POD_OBJECT_FOREACH(object, p)
        {
            if (p->key == SPA_PROP_mute) spa_pod_get_bool(&p->value, &o->node.mute);
            else if (p->key == SPA_PROP_channelVolumes)
            {
                float v[64];
                const uint32_t n = spa_pod_copy_array(&p->value, SPA_TYPE_Float, v, 64);
                o->volumes.assign(v, v + n);
                o->node.hasVolume = n > 0;
                if (n) o->node.volume = std::cbrt((double)*std::max_element(v, v + n));
            }
        }
        o->owner->mDirty = true;
    }

    void PipewireBackend::onPortParam(void *data, int, uint32_t id, uint32_t, uint32_t, const spa_pod *param)
    {
        auto *o = (Object *)data;
        spa_latency_info l;
        if (id != SPA_PARAM_Latency || !param || spa_latency_parse(param, &l) < 0) return;
        // Each port has two: what lies behind it in its own direction is the device's delay.
        if ((l.direction == SPA_DIRECTION_OUTPUT) != o->port.output) return;
        o->port.latency.blocks = l.max_quantum;
        o->port.latency.frames = l.max_rate;
        o->port.latency.ns = (double)l.max_ns;
        o->owner->mDirty = true;
    }
    void PipewireBackend::onLinkInfo(void *data, const pw_link_info *info)
    {
        auto *o = (Object *)data;
        o->link.state = info->state == PW_LINK_STATE_ERROR && info->error ? std::string("error: ") + info->error : pw_link_state_as_string(info->state);
        o->owner->mDirty = true;
    }

    int PipewireBackend::onProperty(void *data, uint32_t subject, const char *key, const char *, const char *value)
    {
        auto *o = (Object *)data;
        if (subject == 0) o->owner->property(o->kind, key, value);
        return 0;
    }
    /** {"name":"x"} -> x */
    static std::string nameIn(const char *json)
    {
        spa_json it[2];
        char key[64], name[512];
        const char *skip;
        spa_json_init(&it[0], json, std::strlen(json));
        if (spa_json_enter_object(&it[0], &it[1]) <= 0) return "";
        while (spa_json_get_string(&it[1], key, sizeof key) > 0)
        {
            if (!std::strcmp(key, "name")) return spa_json_get_string(&it[1], name, sizeof name) > 0 ? name : "";
            if (spa_json_next(&it[1], &skip) <= 0) break;
        }
        return "";
    }
    void PipewireBackend::property(Kind kind, const char *key, const char *value)
    {
        const std::string k = key ? key : "";          // no key: all of them are gone
        const auto is = [&](const char *name) { return !key || k == name; };
        if (kind == Kind::Settings)
        {
            const int v = value ? std::atoi(value) : 0;
            if (is("clock.rate")) mClock.rate = v;
            if (is("clock.quantum")) mClock.quantum = v;
            if (is("clock.force-rate")) mClock.forcedRate = v;
            if (is("clock.force-quantum")) mClock.forcedQuantum = v;
        }
        else
        {
            if (is("default.audio.sink")) mOutput = value ? nameIn(value) : "";
            if (is("default.audio.source")) mInput = value ? nameIn(value) : "";
        }
        mDirty = true;
    }

    void PipewireBackend::rebuild()
    {
        Graph g;
        g.available = true;
        g.clock = mClock;
        g.output = mOutput;
        g.input = mInput;
        std::set<uint32_t> sounding;
        for (const auto &o : mObjects)
        {
            if (o.second.kind == Kind::Port) sounding.insert(o.second.port.node);
            g.hasDefaults = g.hasDefaults || o.second.kind == Kind::Defaults;
        }
        g.countsXruns = mProfilerId != 0;
        for (const auto &x : mObjects)
        {
            const Object &o = x.second;
            if (o.kind == Kind::Device)
            {
                Device d = o.device;
                for (const auto &p : o.profiles) d.profiles.push_back(p.second);
                g.devices[x.first] = d;
            }
            // PipeWire's own drivers are nodes too, with no class and no ports.
            if (o.kind == Kind::Node && (contains(o.node.mediaClass, "Audio") || sounding.count(x.first))) g.nodes[x.first] = o.node;
        }
        for (const auto &x : mObjects)
            if (x.second.kind == Kind::Port && g.nodes.count(x.second.port.node)) g.ports[x.first] = x.second.port;
        for (const auto &x : mObjects)
            if (x.second.kind == Kind::Link && g.ports.count(x.second.link.output) && g.ports.count(x.second.link.input)) g.links[x.first] = x.second.link;
        mGraph = std::move(g);
    }

    // ── blocks ───────────────────────────────────────────────────────────────────────────────

    void PipewireBackend::watchBlocks(bool on)
    {
        mWatch = on;
        if (mCore) bindProfiler();
    }
    void PipewireBackend::bindProfiler()
    {
        Object *o = mProfilerId ? object(Kind::Profiler, mProfilerId) : nullptr;
        if (!o || mWatch == (o->proxy != nullptr)) return;
        if (mWatch) follow(*o, PW_TYPE_INTERFACE_Profiler, PW_VERSION_PROFILER);
        else unfollow(*o);
    }
    void PipewireBackend::onProfile(void *data, const spa_pod *pod) { ((Object *)data)->owner->profile(pod); }

    void PipewireBackend::profile(const spa_pod *pod)
    {
        if (!mReady || !onBlock || !spa_pod_is_struct(pod)) return;
        // SPA_POD_STRUCT_FOREACH, which is not C++.
        const void *body = SPA_POD_BODY_CONST(pod);
        const uint32_t size = SPA_POD_BODY_SIZE(pod);
        for (auto *item = (const spa_pod *)body; spa_pod_is_inside(body, size, item); item = (const spa_pod *)spa_pod_next(item))
        {
            if (!spa_pod_is_object_type(item, SPA_TYPE_OBJECT_Profiler)) continue;
            BlockReport b;
            int64_t signal = 0, end = 0;
            const spa_pod_prop *p;
            SPA_POD_OBJECT_FOREACH((const spa_pod_object *)item, p)
            {
                int32_t id = 0, status = 0;
                int64_t was = 0, sig = 0, awake = 0, finish = 0;
                const char *name = nullptr;
                switch (p->key)
                {
                case SPA_PROFILER_info:
                {
                    int64_t counter;
                    float fast = 0, medium = 0, slow = 0;
                    int32_t xruns = 0;
                    if (spa_pod_parse_struct(&p->value, SPA_POD_Long(&counter), SPA_POD_Float(&fast), SPA_POD_Float(&medium), SPA_POD_Float(&slow), SPA_POD_Int(&xruns)) < 0) break;
                    b.load = medium;
                    b.xruns = xruns;
                    break;
                }
                case SPA_PROFILER_clock:
                {
                    int32_t flags, clock;
                    int64_t nsec, position, duration = 0;
                    spa_fraction rate{0, 0};
                    if (spa_pod_parse_struct(&p->value, SPA_POD_Int(&flags), SPA_POD_Int(&clock), SPA_POD_String(&name), SPA_POD_Long(&nsec),
                                             SPA_POD_Fraction(&rate), SPA_POD_Long(&position), SPA_POD_Long(&duration)) < 0) break;
                    b.rate = (int)rate.denom;
                    b.quantum = (int)duration;
                    break;
                }
                case SPA_PROFILER_driverBlock:
                case SPA_PROFILER_followerBlock:
                    if (spa_pod_parse_struct(&p->value, SPA_POD_Int(&id), SPA_POD_String(&name), SPA_POD_Long(&was), SPA_POD_Long(&sig),
                                             SPA_POD_Long(&awake), SPA_POD_Long(&finish), SPA_POD_Int(&status)) < 0) break;
                    end = std::max(end, finish);
                    if (p->key == SPA_PROFILER_driverBlock)
                    {
                        b.driver = (uint32_t)id;
                        b.driverName = name ? name : "";
                        b.at = signal = sig;
                        break;
                    }
                    b.followers.push_back((uint32_t)id);
                    // pw_node_activation: 0 not triggered, 1 triggered, 2 awake, 3 finished. A node at 0 waited for
                    // another one, or has only just joined.
                    if (status == 1 || status == 2) b.unfinished.push_back(name ? name : std::to_string(id));
                    break;
                }
            }
            if (end > signal) b.busyMs = (double)(end - signal) / 1e6;
            if (b.driver && b.rate && b.quantum) onBlock(b);
        }
    }

    // ── requests ─────────────────────────────────────────────────────────────────────────────

    bool PipewireBackend::sent(const std::string &what, int result, std::string &e)
    {
        if (result < 0) { e = spa_strerror(result); return false; }
        mUnsent = true;
        if (SPA_RESULT_IS_ASYNC(result)) mAsked[SPA_RESULT_ASYNC_SEQ(result)] = what;
        while (mAsked.size() > 64) mAsked.erase(mAsked.begin());
        return true;
    }

    bool PipewireBackend::doLink(const std::string &what, uint32_t output, uint32_t input, std::string &e)
    {
        const Object *a = object(Kind::Port, output), *b = object(Kind::Port, input);
        if (!a || !b) { e = "a port is gone"; return false; }
        const std::string on = std::to_string(a->port.node), op = std::to_string(output), in = std::to_string(b->port.node), ip = std::to_string(input);
        const spa_dict_item items[] = {{PW_KEY_LINK_OUTPUT_NODE, on.c_str()}, {PW_KEY_LINK_OUTPUT_PORT, op.c_str()}, {PW_KEY_LINK_INPUT_NODE, in.c_str()},
                                       {PW_KEY_LINK_INPUT_PORT, ip.c_str()}, {PW_KEY_OBJECT_LINGER, "true"}};  // it outlives this program (R-AUDIO-1)
        const spa_dict props{0, 5, items};
        auto *proxy = (pw_proxy *)pw_core_create_object(mCore, "link-factory", PW_TYPE_INTERFACE_Link, PW_VERSION_LINK, &props, 0);
        if (!proxy) { e = std::strerror(errno); return false; }
        mUnsent = true;
        mCreating.emplace_back();
        Creating &c = mCreating.back();
        c.owner = this;
        c.what = what;
        c.proxy = proxy;
        pw_proxy_add_listener(proxy, &c.hook, &table<pw_proxy_events>([](pw_proxy_events &x) {
            x.version = PW_VERSION_PROXY_EVENTS;
            x.removed = onCreateRemoved;
            x.error = onCreateError;
        }), &c);
        return true;
    }
    void PipewireBackend::onCreateRemoved(void *data) { ((Creating *)data)->dead = true; }
    void PipewireBackend::onCreateError(void *data, int, int res, const char *message)
    {
        auto *c = (Creating *)data;
        c->owner->mFailures.emplace_back(c->what, message ? message : spa_strerror(res));
        c->dead = true;
    }

    bool PipewireBackend::doUnlink(const std::string &what, uint32_t link, std::string &e)
    {
        return sent(what, pw_registry_destroy(mRegistry, link), e);
    }

    bool PipewireBackend::doDefault(const std::string &what, bool output, const std::string &node, std::string &e)
    {
        Object *o = object(Kind::Defaults);
        if (!o || !o->proxy) { e = "PipeWire has no 'default' metadata"; return false; }
        std::string name;
        for (const char c : node) name += (c == '"' || c == '\\' ? "\\" : "") + std::string(1, c);
        // `configured` is what a person chose; the session manager answers with default.audio.*.
        return sent(what, pw_metadata_set_property((pw_metadata *)o->proxy, 0, output ? "default.configured.audio.sink" : "default.configured.audio.source",
                                                   "Spa:String:JSON", ("{ \"name\": \"" + name + "\" }").c_str()), e);
    }

    bool PipewireBackend::doClock(const std::string &what, int rate, int quantum, std::string &e)
    {
        Object *o = object(Kind::Settings);
        if (!o || !o->proxy) { e = "PipeWire has no 'settings' metadata"; return false; }
        auto *m = (pw_metadata *)o->proxy;
        return (rate < 0 || sent(what, pw_metadata_set_property(m, 0, "clock.force-rate", "", std::to_string(rate).c_str()), e))
            && (quantum < 0 || sent(what, pw_metadata_set_property(m, 0, "clock.force-quantum", "", std::to_string(quantum).c_str()), e));
    }

    bool PipewireBackend::doVolume(const std::string &what, uint32_t node, double volume, std::string &e)
    {
        const Object *o = object(Kind::Node, node);
        if (!o || o->volumes.empty()) { e = "the node has no volume"; return false; }
        // Keep the balance: the loudest channel gets the volume, the others keep their distance.
        std::vector<float> v = o->volumes;
        const float loudest = *std::max_element(v.begin(), v.end()), want = (float)(volume * volume * volume);
        for (float &x : v) x = loudest > 0 ? x / loudest * want : want;
        return setProps(what, node, &v, nullptr, e);
    }
    bool PipewireBackend::doMute(const std::string &what, uint32_t node, bool mute, std::string &e) { return setProps(what, node, nullptr, &mute, e); }

    bool PipewireBackend::setProps(const std::string &what, uint32_t node, const std::vector<float> *volumes, const bool *mute, std::string &e)
    {
        Object *o = object(Kind::Node, node);
        if (!o || !o->proxy) { e = "the node is gone"; return false; }
        uint8_t buffer[1024];
        spa_pod_builder b;
        spa_pod_builder_init(&b, buffer, sizeof buffer);
        spa_pod_frame route, props;
        // A card's volume belongs to its route: there it moves the hardware mixer and is remembered.
        Object *card = o->node.device ? object(Kind::Device, o->node.device) : nullptr;
        const auto r = card ? card->routes.find(o->profileDevice) : std::map<int, int>::iterator();
        const bool byRoute = card && card->proxy && r != card->routes.end();
        if (byRoute)
        {
            spa_pod_builder_push_object(&b, &route, SPA_TYPE_OBJECT_ParamRoute, SPA_PARAM_Route);
            spa_pod_builder_add(&b, SPA_PARAM_ROUTE_index, SPA_POD_Int(r->second), SPA_PARAM_ROUTE_device, SPA_POD_Int(o->profileDevice), 0);
            spa_pod_builder_prop(&b, SPA_PARAM_ROUTE_props, 0);
        }
        spa_pod_builder_push_object(&b, &props, SPA_TYPE_OBJECT_Props, byRoute ? SPA_PARAM_Route : SPA_PARAM_Props);
        if (volumes) spa_pod_builder_add(&b, SPA_PROP_channelVolumes, SPA_POD_Array(sizeof(float), SPA_TYPE_Float, (uint32_t)volumes->size(), volumes->data()), 0);
        if (mute) spa_pod_builder_add(&b, SPA_PROP_mute, SPA_POD_Bool(*mute), 0);
        auto *pod = (spa_pod *)spa_pod_builder_pop(&b, &props);
        if (byRoute)
        {
            spa_pod_builder_add(&b, SPA_PARAM_ROUTE_save, SPA_POD_Bool(true), 0);
            pod = (spa_pod *)spa_pod_builder_pop(&b, &route);
        }
        if (!pod) { e = "too many channels"; return false; }
        return sent(what, byRoute ? pw_device_set_param((pw_device *)card->proxy, SPA_PARAM_Route, 0, pod) : pw_node_set_param((pw_node *)o->proxy, SPA_PARAM_Props, 0, pod), e);
    }

    bool PipewireBackend::doProfile(const std::string &what, uint32_t device, int index, std::string &e)
    {
        Object *o = object(Kind::Device, device);
        if (!o || !o->proxy) { e = "the device is gone"; return false; }
        uint8_t buffer[256];
        spa_pod_builder b;
        spa_pod_builder_init(&b, buffer, sizeof buffer);
        spa_pod_frame f;
        spa_pod_builder_push_object(&b, &f, SPA_TYPE_OBJECT_ParamProfile, SPA_PARAM_Profile);
        spa_pod_builder_add(&b, SPA_PARAM_PROFILE_index, SPA_POD_Int(index), SPA_PARAM_PROFILE_save, SPA_POD_Bool(true), 0);
        return sent(what, pw_device_set_param((pw_device *)o->proxy, SPA_PARAM_Profile, 0, (spa_pod *)spa_pod_builder_pop(&b, &f)), e);
    }
}
}
