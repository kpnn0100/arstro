/*
 *  synos-video — Preview: the newest frame and the monitoring numbers in shared memory (R-VIDEO-12).
 *  This header is all an app needs. It depends on nothing but the C++ library.
 *
 *  The file is `<runtime dir>/video.preview` (`get preview_path` gives the path). synos-video makes it
 *  once and never replaces, shrinks or removes it, so a mapping stays good when the service restarts.
 *
 *      PreviewReader preview;
 *      preview.open(path);                       // again later when it fails: the service may start after you
 *      // every frame of the screen:
 *      preview.wantFrames();                     // this is what keeps the camera running
 *      if (preview.read(pixels, info)) upload(pixels, info.width, info.height);
 *
 *  Pixels are B G R A bytes, A = 255: Cairo's ARGB32/RGB24, GL_BGRA. Rows have no padding.
 *
 *  HOW IT WORKS. Three slots. Frame number n is in slot n % 3; `latest` is the newest finished one (0:
 *  none). A slot's `seq` is odd while it is written and changes with every write, so a reader copies and
 *  then checks that `seq` did not move. The writer never waits for a reader.
 *  A reader keeps the capture alive by writing CLOCK_MONOTONIC nanoseconds to `viewer`. When nobody has for
 *  5 s the capture stops, so a viewer that crashed does not keep the camera on.
 */
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace arstro
{
namespace video
{
    constexpr int kHistBins = 128, kWaveColumns = 128, kWaveLevels = 64, kPreviewSlots = 3;
    constexpr int kPreviewMaxWidth = 1920, kPreviewMaxHeight = 1920;
    constexpr size_t kPreviewHeaderBytes = 16384, kPreviewSlotBytes = (size_t)kPreviewMaxWidth * kPreviewMaxHeight * 4;
    constexpr size_t kPreviewBytes = kPreviewHeaderBytes + kPreviewSlots * kPreviewSlotBytes;  // sparse: untouched pages cost nothing

    struct PreviewSlot  // 48 bytes
    {
        std::atomic<uint32_t> seq;
        uint32_t width, height, stride;
        uint64_t frame;     // the number in `latest`
        uint64_t captured;  // the source's own frame counter
        uint64_t pts;       // CLOCK_MONOTONIC ns when it was captured
        uint64_t reserved;
    };
    struct PreviewHeader
    {
        char magic[8];                    //   0  "SYNOSPV1"
        uint32_t headerBytes, slotBytes;  //   8  where slot 0 starts, and how far apart the slots are
        uint32_t slots, format;           //  16  3; 1 = BGRA
        std::atomic<uint64_t> latest;     //  24
        std::atomic<uint64_t> viewer;     //  32  written by readers
        std::atomic<uint32_t> service;    //  40  pid of the running service, 0 when it ended
        uint32_t reserved;                //  44
        PreviewSlot slot[kPreviewSlots];  //  48
        // the monitoring numbers, about four times a second, under their own seqlock
        std::atomic<uint32_t> scopeSeq;   // 192
        float mean, black, white, zebra;  // 196
        float bands[6];                   // 212
        float focus, peaking;             // 236
        float audioPeak[2];               // 244  dBFS, -120 when there is no sound
        uint32_t reserved2;               // 252
        uint8_t hist[kHistBins];          // 256
        uint8_t wave[kWaveLevels * kWaveColumns];  // 384  row 0 = black
    };
    static_assert(sizeof(PreviewSlot) == 48 && offsetof(PreviewHeader, slot) == 48, "the shared layout is a contract");
    static_assert(offsetof(PreviewHeader, scopeSeq) == 192 && offsetof(PreviewHeader, hist) == 256, "the shared layout is a contract");
    static_assert(sizeof(PreviewHeader) <= kPreviewHeaderBytes, "the header has its own pages");
    static_assert(std::atomic<uint64_t>::is_always_lock_free, "shared memory needs lock-free atomics");

    struct PreviewInfo { int width = 0, height = 0; uint64_t frame = 0, captured = 0, pts = 0; };
    struct PreviewScopes
    {
        float mean = 0, black = 0, white = 0, zebra = 0, bands[6] = {}, focus = 0, peaking = 0, audioPeak[2] = {-120, -120};
        uint8_t hist[kHistBins] = {}, wave[kWaveLevels * kWaveColumns] = {};
    };

    class PreviewReader
    {
    public:
        PreviewReader() = default;
        ~PreviewReader() { close(); }
        PreviewReader(const PreviewReader &) = delete;
        PreviewReader &operator=(const PreviewReader &) = delete;

        bool open(const std::string &path)
        {
            close();
            const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
            if (fd < 0) return false;
            struct stat st{};
            void *m = MAP_FAILED;
            if (::fstat(fd, &st) == 0 && (size_t)st.st_size == kPreviewBytes) m = ::mmap(nullptr, kPreviewBytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
            ::close(fd);
            if (m == MAP_FAILED) return false;
            h = static_cast<PreviewHeader *>(m);
            if (std::memcmp(h->magic, "SYNOSPV1", 8) != 0 || h->headerBytes != kPreviewHeaderBytes || h->slotBytes != kPreviewSlotBytes) { close(); return false; }
            return true;
        }
        void close() { if (h) ::munmap(h, kPreviewBytes); h = nullptr; }
        bool isOpen() const { return h != nullptr; }
        bool serviceRunning() const { return h && h->service.load(std::memory_order_acquire) != 0; }

        /** Call it while the picture is on the screen; it starts the capture within half a second. */
        void wantFrames() { if (h) h->viewer.store(now(), std::memory_order_release); }

        /** Copy the newest frame. False when there is nothing newer than info.frame (keep one `info`). */
        bool read(std::vector<uint8_t> &bgra, PreviewInfo &info) const
        {
            for (int tries = 0; h && tries < 4; ++tries)
            {
                const uint64_t n = h->latest.load(std::memory_order_acquire);
                if (n == 0 || n == info.frame) return false;
                const PreviewSlot &s = h->slot[n % kPreviewSlots];
                const uint32_t before = s.seq.load(std::memory_order_acquire);
                if (before & 1) continue;
                PreviewInfo i;
                i.width = (int)s.width; i.height = (int)s.height; i.frame = s.frame; i.captured = s.captured; i.pts = s.pts;
                const size_t bytes = (size_t)s.width * s.height * 4;
                if (s.width > (uint32_t)kPreviewMaxWidth || s.height > (uint32_t)kPreviewMaxHeight) continue;
                bgra.resize(bytes);
                std::memcpy(bgra.data(), reinterpret_cast<const uint8_t *>(h) + kPreviewHeaderBytes + (size_t)(n % kPreviewSlots) * kPreviewSlotBytes, bytes);
                std::atomic_thread_fence(std::memory_order_acquire);
                if (s.seq.load(std::memory_order_relaxed) != before) continue;
                info = i;
                return true;
            }
            return false;
        }
        bool scopes(PreviewScopes &o) const
        {
            for (int tries = 0; h && tries < 4; ++tries)
            {
                const uint32_t before = h->scopeSeq.load(std::memory_order_acquire);
                if (before == 0 || (before & 1)) continue;
                o.mean = h->mean; o.black = h->black; o.white = h->white; o.zebra = h->zebra; o.focus = h->focus; o.peaking = h->peaking;
                std::memcpy(o.bands, h->bands, sizeof o.bands);
                std::memcpy(o.audioPeak, h->audioPeak, sizeof o.audioPeak);
                std::memcpy(o.hist, h->hist, sizeof o.hist);
                std::memcpy(o.wave, h->wave, sizeof o.wave);
                std::atomic_thread_fence(std::memory_order_acquire);
                if (h->scopeSeq.load(std::memory_order_relaxed) == before) return true;
            }
            return false;
        }
        const PreviewHeader *header() const { return h; }

        static uint64_t now()
        {
            timespec t{};
            ::clock_gettime(CLOCK_MONOTONIC, &t);
            return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
        }

    private:
        PreviewHeader *h = nullptr;
    };
}
}
