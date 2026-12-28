#include "audio/Stream.h"
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <pthread.h>
#include <sched.h>
#include <vector>
#ifdef SYNOS_HAVE_PIPEWIRE
#include <pipewire/filter.h>
#include <pipewire/pipewire.h>
#endif

namespace arstro
{
namespace audio
{
    static bool legal(const Config &c, const Callback &callback, std::string &error)
    {
        if (c.name.empty()) error = "a stream needs a name";
        else if (c.name.find_first_of(":\n\"") != std::string::npos) error = "a stream's name has no ':', quote or line break: '" + c.name + "'";
        else if (c.inputs < 0 || c.outputs < 0 || c.inputs > 64 || c.outputs > 64) error = "inputs and outputs are from 0 to 64";
        else if (c.inputs + c.outputs == 0) error = "a stream needs an input or an output";
        else if (c.quantum && (c.quantum < 16 || c.quantum > (int)kMaxFrames)) error = "quantum: from 16 to " + std::to_string(kMaxFrames) + ", or 0";
        else if (!callback) error = "a stream needs a callback";
        else return true;
        return false;
    }

#ifdef SYNOS_HAVE_PIPEWIRE

    struct Stream::Impl
    {
        pw_thread_loop *loop = nullptr;
        pw_context *context = nullptr;
        pw_core *core = nullptr;
        pw_filter *filter = nullptr;
        spa_hook coreHook{}, filterHook{};
        Callback callback;
        std::vector<void *> inPorts, outPorts;
        // Made before the first block; the real-time thread only fills them.
        std::vector<const float *> in;
        std::vector<float *> out;
        std::vector<float> silence, spill;
        std::atomic<uint32_t> rate{0}, frames{0};
        std::atomic<uint64_t> blocks{0};
        std::atomic<bool> realtime{false}, ended{false};
        std::string why;            // guarded by the loop's lock

        static void process(void *data, spa_io_position *position)
        {
            Impl &d = *(Impl *)data;
            const uint32_t n = (uint32_t)position->clock.duration;
            if (!n || n > kMaxFrames) return;
            if (d.blocks.load(std::memory_order_relaxed) == 0)
            {
                int policy = 0;
                sched_param p{};
                pthread_getschedparam(pthread_self(), &policy, &p);
                d.realtime.store((policy & ~SCHED_RESET_ON_FORK) == SCHED_FIFO || (policy & ~SCHED_RESET_ON_FORK) == SCHED_RR, std::memory_order_relaxed);
            }
            for (size_t i = 0; i < d.in.size(); ++i)
            {
                const auto *b = (const float *)pw_filter_get_dsp_buffer(d.inPorts[i], n);
                d.in[i] = b ? b : d.silence.data();
            }
            for (size_t i = 0; i < d.out.size(); ++i)
            {
                // Without a listener a port has no buffer; the callback writes all the same.
                auto *b = (float *)pw_filter_get_dsp_buffer(d.outPorts[i], n);
                d.out[i] = b ? b : d.spill.data();
                std::memset(d.out[i], 0, n * sizeof(float));
            }
            const uint32_t rate = position->clock.rate.denom;
            d.callback({d.in.data(), d.out.data(), (uint32_t)d.in.size(), (uint32_t)d.out.size(), n, rate, position->clock.position});
            d.rate.store(rate, std::memory_order_relaxed);
            d.frames.store(n, std::memory_order_relaxed);
            d.blocks.fetch_add(1, std::memory_order_release);
        }
        void end(const std::string &reason)
        {
            if (why.empty()) why = reason;
            ended = true;
            pw_thread_loop_signal(loop, false);
        }
        static void onState(void *data, pw_filter_state, pw_filter_state state, const char *error)
        {
            Impl &d = *(Impl *)data;
            if (state == PW_FILTER_STATE_ERROR) d.end(error ? error : "the stream failed");
            else pw_thread_loop_signal(d.loop, false);
        }
        static void onCoreError(void *data, uint32_t id, int, int res, const char *message)
        {
            if (id == PW_ID_CORE && res == -EPIPE) ((Impl *)data)->end(std::string("PipeWire went away: ") + (message ? message : ""));
        }
        ~Impl()
        {
            if (loop) pw_thread_loop_stop(loop);
            if (filter) { spa_hook_remove(&filterHook); pw_filter_destroy(filter); }
            if (core) { spa_hook_remove(&coreHook); pw_core_disconnect(core); }
            if (context) pw_context_destroy(context);
            if (loop) pw_thread_loop_destroy(loop);
            // No pw_deinit: in 0.3.48 the first one ends the library for every other stream of the app.
        }
    };

    bool Stream::open(const Config &config, Callback callback, std::string &error)
    {
        close();
        if (!legal(config, callback, error)) return false;
        static const pw_filter_events filterEvents = [] {
            pw_filter_events e{};
            e.version = PW_VERSION_FILTER_EVENTS;
            e.state_changed = Impl::onState;
            e.process = Impl::process;
            return e;
        }();
        static const pw_core_events coreEvents = [] {
            pw_core_events e{};
            e.version = PW_VERSION_CORE_EVENTS;
            e.error = Impl::onCoreError;
            return e;
        }();

        pw_init(nullptr, nullptr);
        auto p = std::make_unique<Impl>();
        p->callback = std::move(callback);
        p->silence.assign(kMaxFrames, 0);
        p->spill.assign(kMaxFrames, 0);
        const auto failed = [&](const std::string &what) {
            error = what + ": " + std::strerror(errno);
            return false;
        };
        p->loop = pw_thread_loop_new(config.name.c_str(), nullptr);
        if (!p->loop) return failed("no thread for the stream");
        // This configuration is the one that asks for a real-time thread.
        p->context = pw_context_new(pw_thread_loop_get_loop(p->loop), pw_properties_new(PW_KEY_CONFIG_NAME, "client-rt.conf", nullptr), 0);
        if (!p->context) p->context = pw_context_new(pw_thread_loop_get_loop(p->loop), nullptr, 0);
        if (!p->context) return failed("libpipewire does not start");
        p->core = pw_context_connect(p->context, nullptr, 0);
        if (!p->core) return failed("cannot connect to PipeWire");
        pw_core_add_listener(p->core, &p->coreHook, &coreEvents, p.get());

        pw_properties *props = pw_properties_new(PW_KEY_NODE_NAME, config.name.c_str(), PW_KEY_NODE_DESCRIPTION, (config.description.empty() ? config.name : config.description).c_str(),
                                                 PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Filter", PW_KEY_MEDIA_ROLE, "DSP",
                                                 // Run also when nothing is connected: a sequencer goes on.
                                                 PW_KEY_NODE_ALWAYS_PROCESS, "true", nullptr);
        // The second number only gives the first a scale; 48000 is what nearly every graph runs at.
        if (config.quantum) pw_properties_setf(props, PW_KEY_NODE_LATENCY, "%d/48000", config.quantum);
        p->filter = pw_filter_new(p->core, config.name.c_str(), props);
        if (!p->filter) return failed("no node for the stream");
        pw_filter_add_listener(p->filter, &p->filterHook, &filterEvents, p.get());

        const auto port = [&](pw_direction direction, int i, int of) {
            static const char *kStereo[] = {"FL", "FR"};
            pw_properties *q = pw_properties_new(PW_KEY_FORMAT_DSP, "32 bit float mono audio", nullptr);
            pw_properties_setf(q, PW_KEY_PORT_NAME, "%s_%d", direction == PW_DIRECTION_INPUT ? "in" : "out", i + 1);
            if (of <= 2) pw_properties_set(q, PW_KEY_AUDIO_CHANNEL, of == 1 ? "MONO" : kStereo[i]);
            return pw_filter_add_port(p->filter, direction, PW_FILTER_PORT_FLAG_MAP_BUFFERS, sizeof(void *), q, nullptr, 0);
        };
        for (int i = 0; i < config.inputs; ++i) p->inPorts.push_back(port(PW_DIRECTION_INPUT, i, config.inputs));
        for (int i = 0; i < config.outputs; ++i) p->outPorts.push_back(port(PW_DIRECTION_OUTPUT, i, config.outputs));
        for (void *x : p->inPorts) if (!x) return failed("no input port");
        for (void *x : p->outPorts) if (!x) return failed("no output port");
        p->in.resize(p->inPorts.size());
        p->out.resize(p->outPorts.size());

        if (pw_filter_connect(p->filter, PW_FILTER_FLAG_RT_PROCESS, nullptr, 0) < 0) return failed("the stream does not connect");
        pw_thread_loop_lock(p->loop);
        if (pw_thread_loop_start(p->loop) < 0) { pw_thread_loop_unlock(p->loop); return failed("no thread for the stream"); }
        const char *ignored = nullptr;
        timespec until{};
        pw_thread_loop_get_time(p->loop, &until, 2 * SPA_NSEC_PER_SEC);
        bool late = false;
        while (!late && !p->ended && pw_filter_get_state(p->filter, &ignored) < PW_FILTER_STATE_PAUSED)
            late = pw_thread_loop_timed_wait_full(p->loop, &until) < 0;
        const std::string why = p->ended ? p->why : late ? "PipeWire did not take the stream in 2 s" : "";
        pw_thread_loop_unlock(p->loop);
        if (!why.empty()) { error = why; return false; }
        d = std::move(p);
        return true;
    }

    void Stream::close() { d.reset(); }
    bool Stream::isOpen() const { return d && !d->ended; }
    std::string Stream::error() const
    {
        if (!d) return "";
        pw_thread_loop_lock(d->loop);
        const std::string why = d->why;
        pw_thread_loop_unlock(d->loop);
        return why;
    }
    uint32_t Stream::rate() const { return d ? d->rate.load() : 0; }
    uint32_t Stream::frames() const { return d ? d->frames.load() : 0; }
    uint64_t Stream::blocks() const { return d ? d->blocks.load(std::memory_order_acquire) : 0; }
    bool Stream::realtime() const { return d && d->realtime; }

#else  // an app still links and runs; it only has no sound, and says why (R-SYNOS-9)

    struct Stream::Impl {};
    bool Stream::open(const Config &config, Callback callback, std::string &error)
    {
        if (legal(config, callback, error)) error = "this build has no PipeWire";
        return false;
    }
    void Stream::close() {}
    bool Stream::isOpen() const { return false; }
    std::string Stream::error() const { return ""; }
    uint32_t Stream::rate() const { return 0; }
    uint32_t Stream::frames() const { return 0; }
    uint64_t Stream::blocks() const { return 0; }
    bool Stream::realtime() const { return false; }

#endif

    Stream::Stream() = default;
    Stream::~Stream() { close(); }
}
}
