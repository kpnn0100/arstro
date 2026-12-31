/*
 *  synos-video — Arh: the raw container of the OrangePi5PlusController, byte for byte (R-VIDEO-1, R-VIDEO-2).
 *
 *  All integers little endian.
 *    header, 4096 bytes:  "ARH1"  u16 version=1  u16 flags (1 finalized, 2 repaired)  u32 4096  u32 JSON length
 *                         u64 frames  u64 audio bytes  u64 duration ns  u64 index offset  16 reserved  JSON, zero padded
 *    chunk, 32 bytes:     type  u32 payload  u64 pts ns  u64 sequence  u32 0  u32 0   then the payload
 *    types:               "VFRM" a frame  "AUDS" PCM  "INDX" (u64 offset, u64 pts) per frame  "END "
 *
 *  THE LOCK. The writer holds flock(LOCK_EX) on the file for as long as it writes. A reader that
 *  follows a running recording, and repair(), ask that lock whether the writer is alive; the kernel
 *  answers "no" after any kind of death. The bytes do not change by it.
 */
#pragma once
#include "Frame.h"
#include "Json.h"
#include <atomic>

namespace arstro
{
namespace video
{
    struct AudioFormat
    {
        bool present = false;
        std::string format = "S16LE";
        int rate = 48000, channels = 2;
        int frameBytes() const { return channels * (format == "S16LE" ? 2 : 4); }
    };

    struct ArhInfo
    {
        Json meta;
        Layout layout;
        int fpsN = 30, fpsD = 1;
        AudioFormat audio;
        bool finalized = false, repaired = false;
        uint64_t frames = 0, audioBytes = 0, duration = 0, indexOffset = 0;
        double fps() const { return (double)fpsN / fpsD; }
    };
    bool readArhInfo(const std::string &path, ArhInfo &out, std::string &error);

    /** The "video" member of the header for a layout. */
    Json arhVideoMeta(const Layout &l, int fpsN, int fpsD);

    class ArhWriter
    {
    public:
        ~ArhWriter();
        /** Creates the file (it must not exist), locks it and writes the header. */
        bool open(const std::string &path, const Json &meta, std::string &error);
        bool video(const uint8_t *data, size_t size, uint64_t pts, uint64_t seq, std::string &error);
        bool audio(const uint8_t *data, size_t size, uint64_t pts, uint64_t firstSample, std::string &error);
        /** Index, end marker, final header, flushed to the disk, lock released. Works after a failed
         *  write too: only complete chunks are kept. */
        bool finalize(std::string &error);
        Json &meta() { return mMeta; }
        uint64_t frames() const { return mIndex.size(); }
        uint64_t bytes() const { return mAt; }

    private:
        bool chunk(const char *type, const uint8_t *data, size_t size, uint64_t pts, uint64_t seq, std::string &error);
        int mFd = -1;
        std::string mPath;
        Json mMeta;
        uint64_t mAt = 0, mAudio = 0, mLastPts = 0;
        bool mBroken = false;
        std::vector<std::pair<uint64_t, uint64_t>> mIndex;
    };

    struct ArhChunk
    {
        bool video = false;
        uint64_t offset = 0;  // of the payload
        uint64_t size = 0, pts = 0, seq = 0;
    };

    /** Walks the chunks, stepping over damage. */
    class ArhReader
    {
    public:
        ~ArhReader();
        /** `follow`: at the end of the file wait for more, for as long as the writer lives. */
        bool open(const std::string &path, bool follow, std::string &error);
        const ArhInfo &info() const { return mInfo; }
        bool next(ArhChunk &c);
        /** The video as a constant frame rate sequence: a gap in the source's counter repeats the
         *  previous frame, at most 10 s of it. The coders and the lossless check walk exactly this. */
        bool nextFrame(ArhChunk &c, bool &repeated);
        bool read(const ArhChunk &c, uint8_t *out);
        /** Exact when finalized, else worked out from the file's size. */
        uint64_t estimateFrames() const;
        const std::vector<std::pair<uint64_t, uint64_t>> &damaged() const { return mDamaged; }
        /** Where the valid chunks end, once next() returned false. */
        uint64_t end() const { return mEnd; }
        /** Set from another thread to end a wait. */
        std::atomic<bool> stop{false};

    private:
        friend bool repairArh(const std::string &, Json &, std::string &);
        int mFd = -1;
        bool mFollow = false, mDone = false;
        ArhInfo mInfo;
        uint64_t mPos = 4096, mEnd = 4096, mLastPts = 0;
        std::vector<std::pair<uint64_t, uint64_t>> mDamaged;
        // nextFrame
        bool mHasPrev = false;
        ArhChunk mPrev, mNext;
        uint64_t mRepeat = 0;
    };

    /** Where each frame's chunk begins, and its time; false when a finished file has no good index. */
    bool readArhIndex(const std::string &path, const ArhInfo &info, std::vector<std::pair<uint64_t, uint64_t>> &out);
    /** The frame or sound chunk that begins at `pos`. False at the end, and where the file is damaged. */
    bool readArhChunk(int fd, const ArhInfo &info, uint64_t pos, ArhChunk &c);

    /** True when a living process is writing the file. */
    bool arhBeingWritten(const std::string &path);
    /** Finalize a file that was cut off. `note` is {"frames","dropped_bytes","damaged","at"}, or null when
     *  there was nothing to do. Refuses a file somebody writes. */
    bool repairArh(const std::string &path, Json &note, std::string &error);
}
}
