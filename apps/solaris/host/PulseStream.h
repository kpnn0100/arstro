/*
 *  solaris_host — one stream of the sound server that never waits without a limit (R-DEV-12, D-37): libpulse's
 *  asynchronous API on a thread of its own. "simple" waits for ever for a device that has stopped, and with it a stop,
 *  the window and the program's end.
 */
#pragma once
#include <pulse/pulseaudio.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>

namespace arstro
{
namespace solaris_host
{
    class PulseStream
    {
    public:
        ~PulseStream() { close(); }
        PulseStream() = default;
        PulseStream(const PulseStream &) = delete;
        PulseStream &operator=(const PulseStream &) = delete;

        /** `ready` is called on the server's thread when there is room (playback) or sound (record). */
        bool open(bool record, const std::string &device, const char *name, const pa_sample_spec &ss, const pa_buffer_attr &attr,
                  pa_stream_request_cb_t ready, void *ctx, std::string &err);
        void close();
        bool good() const;
        pa_stream *stream() const { return mStream; }
        double latency();
        void flush();

        struct Lock
        {
            explicit Lock(pa_threaded_mainloop *l) : loop(l) { pa_threaded_mainloop_lock(loop); }
            ~Lock() { pa_threaded_mainloop_unlock(loop); }
            pa_threaded_mainloop *loop;
        };
        pa_threaded_mainloop *loop() const { return mLoop; }

    private:
        static void onContext(pa_context *, void *self) { ((PulseStream *)self)->wake(); }
        static void onStream(pa_stream *, void *self) { ((PulseStream *)self)->wake(); }
        void wake();
        template <class F> bool until(F done);
        pa_threaded_mainloop *mLoop = nullptr;
        pa_context *mContext = nullptr;
        pa_stream *mStream = nullptr;
        std::mutex mMx;
        std::condition_variable mCv;
        long long mTurn = 0;
    };
}
}
