/*
 *  synos.terminal — Remote: the shells of one Arstro Remote, over its local socket (R-TERM-1, R-TERM-2).
 *
 *  synos has no shells of its own. Arstro Remote keeps them, so one that was begun in the web page or the
 *  phone goes on here, and one that was begun here goes on there. The protocol is the remote's
 *  (server/arstro_remote/protocol.py): a type byte, a length, a payload. Nothing here waits.
 */
#pragma once
#include "Screen.h"
#include <map>
#include <memory>

namespace arstro
{
namespace ntwb { class Json; }
namespace terminal
{
    struct Shell
    {
        int id = 0;
        int cols = 80, rows = 24, viewers = 0;
        bool ours = false;                // its output comes here
        bool asked = false;               // ... or will
        std::unique_ptr<Screen> screen;   // null until its output has come once
        uint64_t have = 0, replayTo = 0;  // bytes of its output that were read, and where the old ones end
    };

    class Remote
    {
    public:
        /** `slot`: "A", "B", or "" for an install without slots. */
        Remote(std::string path, std::string slot) : mPath(std::move(path)), mSlot(std::move(slot)) {}
        ~Remote();
        Remote(const Remote &) = delete;
        Remote &operator=(const Remote &) = delete;

        const std::string &path() const { return mPath; }
        const std::string &slot() const { return mSlot; }
        bool connected() const { return mFd >= 0; }
        int fd() const { return mFd; }
        /** Read and write what can be; connect again, once a second. True when something changed. */
        bool poll(double nowMs);

        const std::map<int, Shell> &shells() const { return mShells; }
        Shell *shell(int id);
        bool listed() const { return mListed; }   // it has said which shells there are

        void open(int cols, int rows);
        void attach(int id);
        void resize(int id, int cols, int rows);
        void close(int id);
        void write(int id, const std::string &bytes);

        std::function<void(int id)> onOpened;
        std::function<void(int id)> onGone;               // it ended, or the remote did not know it any more
        std::function<void(const std::string &)> onError;

    private:
        void ask(const std::string &op, ntwb::Json message, int id);
        void frame(uint8_t type, const std::string &payload);
        void drop();
        void json(const std::string &text);
        void output(int id, uint64_t offset, const std::string &bytes);
        void listing(const ntwb::Json &terminals);
        void gone(int id);

        struct Asked { std::string op; int id; int cols = 0, rows = 0; };
        const std::string mPath, mSlot;
        int mFd = -1;
        std::string mIn, mOut;
        std::map<long, Asked> mAsked;
        long mNext = 0;
        std::map<int, Shell> mShells;
        double mTried = -1e9;
        bool mListed = false, mChanged = false;
    };

    /** The sockets of every Arstro Remote of this user, by slot. */
    std::vector<std::pair<std::string, std::string>> findRemotes(const std::string &directory);
}
}
