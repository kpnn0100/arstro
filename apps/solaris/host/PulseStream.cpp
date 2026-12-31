#include "PulseStream.h"

namespace arstro
{
namespace solaris_host
{
    static constexpr std::chrono::seconds kOpenLimit{4}; // the server's answer to a connection and to a stream

    void PulseStream::wake()
    {
        { std::lock_guard<std::mutex> l(mMx); ++mTurn; }
        mCv.notify_all();
    }

    /** `done` (asked under the loop's lock) is true, or the limit is over. */
    template <class F> bool PulseStream::until(F done)
    {
        const auto end = std::chrono::steady_clock::now() + kOpenLimit;
        for (;;)
        {
            long long seen;
            { std::lock_guard<std::mutex> l(mMx); seen = mTurn; }
            { Lock l(mLoop); if (done()) return true; }
            std::unique_lock<std::mutex> l(mMx);
            if (!mCv.wait_until(l, end, [&] { return mTurn != seen; })) return false;
        }
    }

    bool PulseStream::open(bool record, const std::string &device, const char *name, const pa_sample_spec &ss, const pa_buffer_attr &attr,
                           pa_stream_request_cb_t ready, void *ctx, std::string &err)
    {
        close();
        const auto fail = [&](const std::string &why) {
            err = "cannot open " + (device.empty() ? std::string(record ? "the default input" : "the default output") : device) + ": " + why;
            close();
            return false;
        };
        mLoop = pa_threaded_mainloop_new();
        if (!mLoop) return fail("no memory");
        mContext = pa_context_new(pa_threaded_mainloop_get_api(mLoop), "Solaris");
        if (!mContext) return fail("no memory");
        pa_context_set_state_callback(mContext, onContext, this);
        if (pa_context_connect(mContext, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0) return fail(pa_strerror(pa_context_errno(mContext)));
        if (pa_threaded_mainloop_start(mLoop) < 0) return fail("its thread did not start");
        pa_context_state_t cs = PA_CONTEXT_UNCONNECTED;
        const bool answered = until([&] { cs = pa_context_get_state(mContext); return cs == PA_CONTEXT_READY || !PA_CONTEXT_IS_GOOD(cs); });
        if (!answered) return fail("the sound server does not answer");
        std::string why;
        {
            Lock l(mLoop);
            if (cs != PA_CONTEXT_READY) why = pa_strerror(pa_context_errno(mContext));
            else if (!(mStream = pa_stream_new(mContext, name, &ss, nullptr))) why = pa_strerror(pa_context_errno(mContext));
            else
            {
                pa_stream_set_state_callback(mStream, onStream, this);
                if (record) pa_stream_set_read_callback(mStream, ready, ctx);
                else pa_stream_set_write_callback(mStream, ready, ctx);
                const auto flags = (pa_stream_flags_t)(PA_STREAM_INTERPOLATE_TIMING | PA_STREAM_ADJUST_LATENCY | PA_STREAM_AUTO_TIMING_UPDATE);
                const char *dev = device.empty() ? nullptr : device.c_str();
                if ((record ? pa_stream_connect_record(mStream, dev, &attr, flags) : pa_stream_connect_playback(mStream, dev, &attr, flags, nullptr, nullptr)) < 0)
                    why = pa_strerror(pa_context_errno(mContext));
            }
        }
        if (!why.empty()) return fail(why);
        pa_stream_state_t st = PA_STREAM_UNCONNECTED;
        if (!until([&] { st = pa_stream_get_state(mStream); return st == PA_STREAM_READY || !PA_STREAM_IS_GOOD(st); })) return fail("the device does not answer");
        if (st != PA_STREAM_READY)
        {
            { Lock l(mLoop); why = pa_strerror(pa_context_errno(mContext)); }
            return fail(why);
        }
        return true;
    }

    void PulseStream::close()
    {
        if (mLoop) pa_threaded_mainloop_stop(mLoop); // joins ITS thread, which never waits for a device
        if (mStream) { pa_stream_disconnect(mStream); pa_stream_unref(mStream); }
        if (mContext) { pa_context_disconnect(mContext); pa_context_unref(mContext); }
        if (mLoop) pa_threaded_mainloop_free(mLoop);
        mStream = nullptr;
        mContext = nullptr;
        mLoop = nullptr;
    }

    bool PulseStream::good() const { return mStream && pa_stream_get_state(mStream) == PA_STREAM_READY; }

    double PulseStream::latency()
    {
        pa_usec_t us = 0;
        int negative = 0;
        return good() && pa_stream_get_latency(mStream, &us, &negative) >= 0 && !negative ? (double)us / 1e6 : 0.0;
    }

    void PulseStream::flush()
    {
        if (good())
            if (pa_operation *o = pa_stream_flush(mStream, nullptr, nullptr)) pa_operation_unref(o);
    }
}
}
