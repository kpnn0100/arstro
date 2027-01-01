#include "PulseBackend.h"
#include <algorithm>
#include <cmath>

namespace arstro
{
namespace audio
{
    namespace
    {
        struct Locked
        {
            pa_threaded_mainloop *loop;
            explicit Locked(pa_threaded_mainloop *l) : loop(l) { pa_threaded_mainloop_lock(loop); }
            ~Locked() { pa_threaded_mainloop_unlock(loop); }
        };
        std::string prop(pa_proplist *p, const char *key)
        {
            const char *v = p ? pa_proplist_gets(p, key) : nullptr;
            return v ? v : "";
        }
        // What the four kinds of node call the same thing.
        uint32_t cardOf(const pa_sink_info &i) { return i.card; }
        uint32_t cardOf(const pa_source_info &i) { return i.card; }
        uint32_t cardOf(const pa_sink_input_info &) { return PA_INVALID_INDEX; }
        uint32_t cardOf(const pa_source_output_info &) { return PA_INVALID_INDEX; }
        std::string stateOf(pa_sink_state_t s) { return s == PA_SINK_RUNNING ? "running" : s == PA_SINK_IDLE ? "idle" : "suspended"; }
        std::string stateOf(pa_source_state_t s) { return s == PA_SOURCE_RUNNING ? "running" : s == PA_SOURCE_IDLE ? "idle" : "suspended"; }
        void describe(Node &n, const pa_sink_info &i) { n.name = i.name; n.description = i.description ? i.description : ""; n.state = stateOf(i.state); }
        void describe(Node &n, const pa_source_info &i) { n.name = i.name; n.description = i.description ? i.description : ""; n.state = stateOf(i.state); }
        template <class Stream> void describe(Node &n, const Stream &i)
        {
            n.name = prop(i.proplist, PA_PROP_APPLICATION_NAME);
            if (n.name.empty()) n.name = i.name ? i.name : "stream";
            n.description = i.name ? i.name : n.name;
            n.state = i.corked ? "idle" : "running";
        }
        bool hasVolume(const pa_sink_info &) { return true; }
        bool hasVolume(const pa_source_info &) { return true; }
        template <class Stream> bool hasVolume(const Stream &i) { return i.has_volume; }
    }

    // ── life ─────────────────────────────────────────────────────────────────────────────────

    void PulseBackend::start(svc::Service &s)
    {
        mSvc = &s;
        mLoop = pa_threaded_mainloop_new();
        if (!mLoop) { mGraph.reason = "libpulse does not start"; return; }
        mGraph.reason = "PulseAudio has not answered yet";
        mWaiting = true;
        {
            Locked l(mLoop);
            connect();
        }
        if (pa_threaded_mainloop_start(mLoop) < 0) { mGraph.reason = "libpulse does not start"; return; }
        {
            // Everything is listed before the first client is answered, and before --once runs its line.
            std::unique_lock<std::mutex> lock(mFirstLock);
            mFirstCome.wait_for(lock, std::chrono::seconds(1), [this] { return mCame; });
            mWaiting = false;
        }
        if (mCame) take(std::move(mFirst));
        s.every(1000, [this] {
            Locked l(mLoop);
            if (!mContext || !PA_CONTEXT_IS_GOOD(pa_context_get_state(mContext))) connect();
        });
    }

    void PulseBackend::stop()
    {
        if (!mLoop) return;
        *mAlive = false;
        {
            Locked l(mLoop);
            // The last request must leave before the connection does.
            if (mContext && pa_context_get_state(mContext) == PA_CONTEXT_READY)
                if (pa_operation *o = pa_context_drain(mContext, [](pa_context *, void *me) { pa_threaded_mainloop_signal(((PulseBackend *)me)->mLoop, 0); }, this))
                {
                    while (pa_operation_get_state(o) == PA_OPERATION_RUNNING && PA_CONTEXT_IS_GOOD(pa_context_get_state(mContext))) pa_threaded_mainloop_wait(mLoop);
                    pa_operation_unref(o);
                }
            disconnect();
        }
        pa_threaded_mainloop_stop(mLoop);
        pa_threaded_mainloop_free(mLoop);
        mLoop = nullptr;
    }

    void PulseBackend::connect()
    {
        disconnect();
        ++mBirth;
        mContext = pa_context_new(pa_threaded_mainloop_get_api(mLoop), "synos-audio");
        pa_context_set_state_callback(mContext, [](pa_context *c, void *p) {
            auto *me = (PulseBackend *)p;
            const pa_context_state_t s = pa_context_get_state(c);
            if (s == PA_CONTEXT_READY)
            {
                pa_context_set_subscribe_callback(c, [](pa_context *, pa_subscription_event_type_t, uint32_t, void *m) { ((PulseBackend *)m)->refresh(); }, me);
                const int all = PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SOURCE | PA_SUBSCRIPTION_MASK_SINK_INPUT | PA_SUBSCRIPTION_MASK_SOURCE_OUTPUT |
                                PA_SUBSCRIPTION_MASK_CARD | PA_SUBSCRIPTION_MASK_SERVER;
                if (pa_operation *o = pa_context_subscribe(c, (pa_subscription_mask_t)all, nullptr, nullptr)) pa_operation_unref(o);
                me->refresh();
            }
            else if (s == PA_CONTEXT_FAILED || s == PA_CONTEXT_TERMINATED)
                me->lost();
            pa_threaded_mainloop_signal(me->mLoop, 0);
        }, this);
        // Without autospawn: a manager does not start what it manages.
        if (pa_context_connect(mContext, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0) lost();
    }

    void PulseBackend::disconnect()
    {
        if (!mContext) return;
        pa_context_set_state_callback(mContext, nullptr, nullptr);
        pa_context_set_subscribe_callback(mContext, nullptr, nullptr);
        pa_context_disconnect(mContext);
        pa_context_unref(mContext);
        mContext = nullptr;
        mLeft = 0;
        mAgain = false;
    }

    void PulseBackend::lost()
    {
        mLeft = 0;
        mAgain = false;
        mNext = Snapshot();
        mNext.graph.reason = std::string("cannot reach PulseAudio: ") + pa_strerror(pa_context_errno(mContext)) + "; trying every second";
        listed();
    }

    // ── reading ──────────────────────────────────────────────────────────────────────────────

    bool PulseBackend::more(PulseBackend *b, int eol)
    {
        if (eol == 0) return true;
        if (b->mLeft > 0 && --b->mLeft == 0) b->listed();
        return false;
    }

    template <class Info> void PulseBackend::add(Kind k, const Info &i, const char *mediaClass)
    {
        Node n;
        n.id = idOf(k, i.index);
        n.birth = mBirth;
        n.mediaClass = mediaClass;
        describe(n, i);
        if (cardOf(i) != PA_INVALID_INDEX) n.device = idOf(Card, cardOf(i));
        n.hasVolume = hasVolume(i);
        n.mute = i.mute;
        // PulseAudio's own scale is the cubic one already (R-AUDIO-13).
        n.volume = n.hasVolume ? std::min(1.0, (double)pa_cvolume_max(&i.volume) / PA_VOLUME_NORM) : 1;
        mNext.volumes[n.id] = i.volume;
        mNext.graph.nodes[n.id] = std::move(n);
    }

    void PulseBackend::refresh()
    {
        // Of a slider's hundred changes the last one counts: one reading at a time, and one more after it.
        if (mLeft) { mAgain = true; return; }
        mNext = Snapshot();
        mNext.graph.available = mNext.graph.hasDefaults = true;
        const auto ask = [this](pa_operation *o) {
            if (!o) return;
            ++mLeft;
            pa_operation_unref(o);
        };
        ask(pa_context_get_server_info(mContext, [](pa_context *, const pa_server_info *i, void *p) {
            auto *me = (PulseBackend *)p;
            me->mDefaultSink = i && i->default_sink_name ? i->default_sink_name : "";
            me->mDefaultSource = i && i->default_source_name ? i->default_source_name : "";
            if (i) me->mNext.graph.clock.rate = (int)i->sample_spec.rate;
            more(me, 1);
        }, this));
        ask(pa_context_get_card_info_list(mContext, [](pa_context *, const pa_card_info *i, int eol, void *p) {
            auto *me = (PulseBackend *)p;
            if (!more(me, eol)) return;
            Device d;
            d.id = idOf(Card, i->index);
            d.birth = me->mBirth;
            d.name = i->name;
            d.description = prop(i->proplist, PA_PROP_DEVICE_DESCRIPTION);
            for (uint32_t n = 0; n < i->n_profiles; ++n)
            {
                const pa_card_profile_info2 &f = *i->profiles2[n];
                d.profiles.push_back({(int)n, f.name, f.description ? f.description : "", f.available != 0});
                if (i->active_profile2 == i->profiles2[n]) d.profile = (int)n;
            }
            me->mNext.graph.devices[d.id] = std::move(d);
        }, this));
        ask(pa_context_get_sink_info_list(mContext, [](pa_context *, const pa_sink_info *i, int eol, void *p) {
            auto *me = (PulseBackend *)p;
            if (!more(me, eol)) return;
            me->add(Sink, *i, "Audio/Sink");
            if (me->mDefaultSink != i->name) return;
            // What the main output does is the nearest there is to "the rate and buffer in force".
            Clock &c = me->mNext.graph.clock;
            c.rate = (int)i->sample_spec.rate;
            c.quantum = (int)std::llround((double)i->configured_latency * c.rate / 1e6);
        }, this));
        ask(pa_context_get_source_info_list(mContext, [](pa_context *, const pa_source_info *i, int eol, void *p) {
            auto *me = (PulseBackend *)p;
            // What a sink plays, offered as a source, is no input of the machine.
            if (more(me, eol) && i->monitor_of_sink == PA_INVALID_INDEX) me->add(Source, *i, "Audio/Source");
        }, this));
        ask(pa_context_get_sink_input_info_list(mContext, [](pa_context *, const pa_sink_input_info *i, int eol, void *p) {
            if (more((PulseBackend *)p, eol)) ((PulseBackend *)p)->add(Playback, *i, "Stream/Output/Audio");
        }, this));
        ask(pa_context_get_source_output_info_list(mContext, [](pa_context *, const pa_source_output_info *i, int eol, void *p) {
            if (more((PulseBackend *)p, eol)) ((PulseBackend *)p)->add(Recording, *i, "Stream/Input/Audio");
        }, this));
    }

    void PulseBackend::listed()
    {
        Snapshot s = std::move(mNext);
        mNext = Snapshot();
        for (const auto &n : s.graph.nodes)
        {
            if (n.second.mediaClass == "Audio/Sink" && n.second.name == mDefaultSink) s.graph.output = mDefaultSink;
            if (n.second.mediaClass == "Audio/Source" && n.second.name == mDefaultSource) s.graph.input = mDefaultSource;
        }
        bool first = false;
        {
            std::lock_guard<std::mutex> lock(mFirstLock);
            first = mWaiting;
            if (first)
            {
                mFirst = std::move(s);
                mCame = true;
                mFirstCome.notify_all();
            }
        }
        if (!first)
            mSvc->post([this, alive = mAlive, s = std::move(s)]() mutable { if (*alive) take(std::move(s)); });
        if (mAgain) { mAgain = false; refresh(); }
    }

    void PulseBackend::take(Snapshot s)
    {
        if (!s.graph.available && !mGraph.available && s.graph.reason == mGraph.reason) return;
        mGraph = std::move(s.graph);
        mVolumes = std::move(s.volumes);
        changed();
    }

    // ── asking ───────────────────────────────────────────────────────────────────────────────

    bool PulseBackend::send(const std::string &what, std::string &e, const std::function<pa_operation *(pa_context_success_cb_t, void *)> &call)
    {
        Locked l(mLoop);
        auto *asked = new Asked{this, what};
        pa_operation *o = call([](pa_context *c, int ok, void *p) {
            std::unique_ptr<Asked> a((Asked *)p);
            if (ok) return;
            PulseBackend *me = a->me;
            me->mSvc->post([me, alive = me->mAlive, what = a->what, why = std::string(pa_strerror(pa_context_errno(c)))] { if (*alive) me->failed(what, why); });
        }, asked);
        if (o) { pa_operation_unref(o); return true; }
        delete asked;
        e = std::string("PulseAudio: ") + pa_strerror(pa_context_errno(mContext));
        return false;
    }

    bool PulseBackend::doClock(const std::string &, int rate, int quantum, std::string &e)
    {
        if (rate <= 0 && quantum <= 0) return true;   // "auto" is what it does
        e = "PulseAudio chooses the rate and the buffer by itself; PipeWire can be asked";
        return false;
    }

    bool PulseBackend::doDefault(const std::string &what, bool output, const std::string &node, std::string &e)
    {
        return send(what, e, [&](pa_context_success_cb_t cb, void *p) {
            return output ? pa_context_set_default_sink(mContext, node.c_str(), cb, p) : pa_context_set_default_source(mContext, node.c_str(), cb, p);
        });
    }

    bool PulseBackend::doVolume(const std::string &what, uint32_t node, double volume, std::string &e)
    {
        const auto old = mVolumes.find(node);
        if (old == mVolumes.end() || !mGraph.nodes.at(node).hasVolume) { e = "it has no volume"; return false; }
        pa_cvolume v = old->second;
        pa_cvolume_scale(&v, (pa_volume_t)std::lround(std::clamp(volume, 0.0, 1.0) * PA_VOLUME_NORM));   // keeps the balance
        const uint32_t index = (node - 1) / Kinds;
        return send(what, e, [&](pa_context_success_cb_t cb, void *p) -> pa_operation * {
            switch ((node - 1) % Kinds)
            {
            case Sink: return pa_context_set_sink_volume_by_index(mContext, index, &v, cb, p);
            case Source: return pa_context_set_source_volume_by_index(mContext, index, &v, cb, p);
            case Playback: return pa_context_set_sink_input_volume(mContext, index, &v, cb, p);
            default: return pa_context_set_source_output_volume(mContext, index, &v, cb, p);
            }
        });
    }

    bool PulseBackend::doMute(const std::string &what, uint32_t node, bool mute, std::string &e)
    {
        const uint32_t index = (node - 1) / Kinds;
        return send(what, e, [&](pa_context_success_cb_t cb, void *p) -> pa_operation * {
            switch ((node - 1) % Kinds)
            {
            case Sink: return pa_context_set_sink_mute_by_index(mContext, index, mute, cb, p);
            case Source: return pa_context_set_source_mute_by_index(mContext, index, mute, cb, p);
            case Playback: return pa_context_set_sink_input_mute(mContext, index, mute, cb, p);
            default: return pa_context_set_source_output_mute(mContext, index, mute, cb, p);
            }
        });
    }

    bool PulseBackend::doProfile(const std::string &what, uint32_t device, int index, std::string &e)
    {
        const auto d = mGraph.devices.find(device);
        if (d == mGraph.devices.end()) { e = "that card has gone"; return false; }
        for (const Profile &f : d->second.profiles)
            if (f.index == index)
                return send(what, e, [&](pa_context_success_cb_t cb, void *p) { return pa_context_set_card_profile_by_name(mContext, d->second.name.c_str(), f.name.c_str(), cb, p); });
        e = "that card has no such profile";
        return false;
    }

    std::unique_ptr<Backend> makePulseBackend() { return std::make_unique<PulseBackend>(); }
}
}
