/*
 *  synos.browser — Pipe: the engine's process and the two pipes to it (R-WEB-3, R-WEB-9).
 *
 *  Messages are JSON, each ended by a zero byte. Two threads stand between them and the app, so that
 *  the app never waits: one writes, one reads. The reader also turns a picture into pixels, so what
 *  reaches the app is a finished picture, and only the newest one.
 */
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace arstro
{
namespace browser
{
    struct Picture
    {
        std::vector<uint8_t> pixels;  // B G R x
        int width = 0, height = 0;
        std::string session;
    };

    /** base64 of a JPEG to pixels. False when it is neither. */
    bool decodePicture(const char *base64, size_t n, Picture &out);

    class Pipe
    {
    public:
        Pipe();
        ~Pipe();
        Pipe(const Pipe &) = delete;
        Pipe &operator=(const Pipe &) = delete;

        bool start(const std::string &program, const std::vector<std::string> &args);
        /** Ask it to end, then make it end. At most `ms`. */
        void stop(int ms);
        bool running() const { return mPid > 0 && !mOver; }
        int fd() const { return mWake; }  // readable when there is something to take

        void send(std::string message);
        /** What came since the last time. */
        std::vector<std::string> take();
        /** The newest picture, if there is one that was not taken. `into` gives its memory back. */
        bool takePicture(Picture &into);

    private:
        void readLoop(int fd);
        void writeLoop(int fd);
        void arrived(const std::string &message);
        void wake();

        int mPid = -1, mWake = -1, mIn = -1, mOut = -1;
        std::atomic<bool> mOver{true};
        std::thread mReader, mWriter;
        std::mutex mLock;
        std::condition_variable mMore;
        std::deque<std::string> mQueue;
        std::vector<std::string> mCame;
        Picture mNew, mWork;
        bool mHasNew = false, mQuit = false;
        long long mAck = 1000000000;  // ids of our own, far from the app's
    };
}
}
