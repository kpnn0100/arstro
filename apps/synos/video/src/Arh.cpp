#include "Arh.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    static constexpr size_t kHeader = 4096, kFixed = 64, kChunk = 32;
    static constexpr uint64_t kSecond = 1000000000ull, kAudioMax = 8u << 20;

    template <class T> static void put(uint8_t *p, T v) { for (size_t i = 0; i < sizeof(T); ++i) p[i] = (uint8_t)((uint64_t)v >> (8 * i)); }
    template <class T> static T get(const uint8_t *p) { uint64_t v = 0; for (size_t i = 0; i < sizeof(T); ++i) v |= (uint64_t)p[i] << (8 * i); return (T)v; }
    static std::string sys(const std::string &what) { return what + ": " + std::strerror(errno); }

    static bool packHeader(const Json &meta, int flags, uint64_t frames, uint64_t audio, uint64_t duration, uint64_t index, uint8_t *out, std::string &error)
    {
        const std::string js = meta.dump();
        if (kFixed + js.size() > kHeader) { error = "the .arh header has no room for " + std::to_string(js.size()) + " bytes of metadata"; return false; }
        std::memset(out, 0, kHeader);
        std::memcpy(out, "ARH1", 4);
        put<uint16_t>(out + 4, 1);
        put<uint16_t>(out + 6, (uint16_t)flags);
        put<uint32_t>(out + 8, (uint32_t)kHeader);
        put<uint32_t>(out + 12, (uint32_t)js.size());
        put<uint64_t>(out + 16, frames);
        put<uint64_t>(out + 24, audio);
        put<uint64_t>(out + 32, duration);
        put<uint64_t>(out + 40, index);
        std::memcpy(out + kFixed, js.data(), js.size());
        return true;
    }
    static void packChunk(uint8_t *o, const char *type, uint64_t size, uint64_t pts, uint64_t seq)
    {
        std::memset(o, 0, kChunk);
        std::memcpy(o, type, 4);
        put<uint32_t>(o + 4, (uint32_t)size);
        put<uint64_t>(o + 8, pts);
        put<uint64_t>(o + 16, seq);
    }

    static bool writeAll(int fd, iovec *v, int n)
    {
        while (n)
        {
            ssize_t got = ::writev(fd, v, n);
            if (got < 0 && errno == EINTR) continue;
            if (got <= 0) { if (got == 0) errno = ENOSPC; return false; }
            while (n && (size_t)got >= v->iov_len) { got -= (ssize_t)v->iov_len; ++v; --n; }
            if (n) { v->iov_base = (char *)v->iov_base + got; v->iov_len -= (size_t)got; }
        }
        return true;
    }

    Json arhVideoMeta(const Layout &l, int fpsN, int fpsD)
    {
        Json offs = Json::array(), strides = Json::array();
        for (size_t o : l.offsets) offs.push((uint64_t)o);
        for (size_t s : l.strides) strides.push((uint64_t)s);
        Json v = Json::object();
        v.set("format", pixName(l.pix)).set("width", l.width).set("height", l.height).set("fps_n", fpsN).set("fps_d", fpsD)
            .set("frame_size", (uint64_t)l.size).set("plane_offsets", offs).set("plane_strides", strides)
            .set("colorimetry", isRgb(l.pix) ? "sRGB" : l.full ? (l.bt709 ? "1:3:5:1" : "1:4:5:1") : l.bt709 ? "bt709" : "bt601")
            .set("caps", std::string("video/x-raw, format=(string)") + pixName(l.pix) + ", width=(int)" + std::to_string(l.width) + ", height=(int)" +
                             std::to_string(l.height) + ", framerate=(fraction)" + std::to_string(fpsN) + "/" + std::to_string(fpsD));
        return v;
    }

    static bool readInfo(int fd, const std::string &path, ArhInfo &out, std::string &error)
    {
        uint8_t h[kHeader];
        if (::pread(fd, h, sizeof h, 0) != (ssize_t)sizeof h) { error = path + ": no ARH header"; return false; }
        if (std::memcmp(h, "ARH1", 4) != 0) { error = path + ": not an ARH file"; return false; }
        const unsigned version = get<uint16_t>(h + 4), flags = get<uint16_t>(h + 6);
        const size_t len = get<uint32_t>(h + 12);
        if (version > 1) { error = path + ": ARH version " + std::to_string(version) + " is not supported"; return false; }
        if (len > kHeader - kFixed) { error = path + ": the ARH header is damaged"; return false; }
        std::string why;
        if (!Json::parse(std::string((const char *)h + kFixed, len), out.meta, why)) { error = path + ": the ARH metadata is damaged: " + why; return false; }
        out.finalized = flags & 1;
        out.repaired = flags & 2;
        out.frames = get<uint64_t>(h + 16);
        out.audioBytes = get<uint64_t>(h + 24);
        out.duration = get<uint64_t>(h + 32);
        out.indexOffset = get<uint64_t>(h + 40);
        const Json &v = out.meta["video"];
        Pix pix;
        if (!pixFromName(v["format"].text(), pix)) { error = path + ": the pixel format '" + v["format"].text() + "' is not supported"; return false; }
        const int64_t w = v["width"].integer(), hh = v["height"].integer();
        if (w < 2 || hh < 2 || w > 16384 || hh > 16384) { error = path + ": the ARH metadata has no usable size"; return false; }
        Layout l = tightLayout(pix, (int)w, (int)hh);
        if (!v["frame_size"].isNull()) l.size = (size_t)v["frame_size"].integer();
        if (!v["plane_offsets"].items().empty())
        {
            l.offsets.clear(); l.strides.clear();
            for (const Json &j : v["plane_offsets"].items()) l.offsets.push_back((size_t)j.integer());
            for (const Json &j : v["plane_strides"].items()) l.strides.push_back((size_t)j.integer());
        }
        const std::string c = v["colorimetry"].text();
        if (!isRgb(pix) && !c.empty())
        {
            l.full = c.compare(0, 2, "1:") == 0;
            if (c == "bt601" || (c.size() > 2 && c[1] == ':' && c[2] == '4')) l.bt709 = false;
            else if (c == "bt709" || (c.size() > 2 && c[1] == ':' && c[2] == '3')) l.bt709 = true;
        }
        if (!sane(l)) { error = path + ": the ARH metadata describes an impossible frame"; return false; }
        out.layout = l;
        out.fpsN = (int)std::max<int64_t>(1, v["fps_n"].integer(30));
        out.fpsD = (int)std::max<int64_t>(1, v["fps_d"].integer(1));
        const Json &a = out.meta["audio"];
        out.audio = {};
        if (a.isObject())
        {
            out.audio.present = true;
            out.audio.format = a["format"].text().empty() ? "S16LE" : a["format"].text();
            out.audio.rate = (int)a["rate"].integer(48000);
            out.audio.channels = (int)a["channels"].integer(2);
        }
        return true;
    }
    bool readArhInfo(const std::string &path, ArhInfo &out, std::string &error)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) { error = sys(path); return false; }
        const bool ok = readInfo(fd, path, out, error);
        ::close(fd);
        return ok;
    }

    // ── writer ───────────────────────────────────────────────────────────────────────────────
    ArhWriter::~ArhWriter() { if (mFd >= 0) ::close(mFd); }
    bool ArhWriter::open(const std::string &path, const Json &meta, std::string &error)
    {
        uint8_t h[kHeader];
        if (!packHeader(meta, 0, 0, 0, 0, 0, h, error)) return false;
        mFd = ::open(path.c_str(), O_RDWR | O_CREAT | O_EXCL | O_CLOEXEC, 0644);
        if (mFd < 0) { error = sys("cannot make " + path); return false; }
        mPath = path;
        mMeta = meta;
        ::flock(mFd, LOCK_EX | LOCK_NB);
        iovec v{h, sizeof h};
        if (!writeAll(mFd, &v, 1)) { error = sys("cannot write " + path); return false; }
        mAt = kHeader;
        return true;
    }
    bool ArhWriter::chunk(const char *type, const uint8_t *data, size_t size, uint64_t pts, uint64_t seq, std::string &error)
    {
        if (mBroken || mFd < 0) { error = "the file is closed after an error"; return false; }
        uint8_t h[kChunk];
        packChunk(h, type, size, pts, seq);
        iovec v[2] = {{h, kChunk}, {const_cast<uint8_t *>(data), size}};
        if (!writeAll(mFd, v, size ? 2 : 1)) { mBroken = true; error = sys("cannot write " + mPath); return false; }
        mAt += kChunk + size;
        return true;
    }
    bool ArhWriter::video(const uint8_t *data, size_t size, uint64_t pts, uint64_t seq, std::string &error)
    {
        const uint64_t at = mAt;
        if (!chunk("VFRM", data, size, pts, seq, error)) return false;
        mIndex.emplace_back(at, pts);
        mLastPts = std::max(mLastPts, pts);
        return true;
    }
    bool ArhWriter::audio(const uint8_t *data, size_t size, uint64_t pts, uint64_t firstSample, std::string &error)
    {
        if (!chunk("AUDS", data, size, pts, firstSample, error)) return false;
        mAudio += size;
        return true;
    }

    static std::vector<uint8_t> packIndex(const std::vector<std::pair<uint64_t, uint64_t>> &index)
    {
        std::vector<uint8_t> b(index.size() * 16 + 1);
        for (size_t i = 0; i < index.size(); ++i) { put<uint64_t>(&b[i * 16], index[i].first); put<uint64_t>(&b[i * 16 + 8], index[i].second); }
        b.pop_back();
        return b;
    }
    /** Cut at `end`, add index and end marker, flush, and only then say "finalized" in the header. */
    static bool closeFile(int fd, uint64_t end, const std::vector<std::pair<uint64_t, uint64_t>> &index, uint64_t duration, const uint8_t *header, std::string &error)
    {
        const std::vector<uint8_t> payload = packIndex(index);
        uint8_t ix[kChunk], fin[kChunk];
        packChunk(ix, "INDX", payload.size(), 0, 0);
        packChunk(fin, "END ", 0, duration, 0);
        iovec v[3] = {{ix, kChunk}, {const_cast<uint8_t *>(payload.data()), payload.size()}, {fin, kChunk}};
        if (::ftruncate(fd, (off_t)end) != 0 || ::lseek(fd, (off_t)end, SEEK_SET) < 0 || !writeAll(fd, v, 3) || ::fsync(fd) != 0 ||
            ::pwrite(fd, header, kHeader, 0) != (ssize_t)kHeader || ::fsync(fd) != 0)
        {
            error = sys("cannot finish the file");
            return false;
        }
        return true;
    }
    bool ArhWriter::finalize(std::string &error)
    {
        if (mFd < 0) { error = "the file is not open"; return false; }
        const uint64_t n = (uint64_t)std::max<int64_t>(1, mMeta["video"]["fps_n"].integer(30)), d = (uint64_t)std::max<int64_t>(1, mMeta["video"]["fps_d"].integer(1));
        const uint64_t duration = mIndex.empty() ? 0 : mIndex.back().second + kSecond * d / n;
        uint8_t h[kHeader];
        bool ok = packHeader(mMeta, 1, mIndex.size(), mAudio, duration, mAt, h, error);
        if (!ok)  // 4 KB: what the manifest holds too can go
        {
            for (const char *k : {"sync", "look", "slate"}) mMeta.erase(k);
            ok = packHeader(mMeta, 1, mIndex.size(), mAudio, duration, mAt, h, error);
        }
        // mAt counts complete chunks only, so a half-written last one is cut here
        ok = ok && closeFile(mFd, mAt, mIndex, duration, h, error);
        ::close(mFd);
        mFd = -1;
        return ok;
    }

    // ── reader ───────────────────────────────────────────────────────────────────────────────
    namespace
    {
        struct Head { char type[4]; uint64_t size, pts, seq, zero; bool is(const char *t) const { return std::memcmp(type, t, 4) == 0; } };
        bool readHead(int fd, uint64_t pos, Head &h)
        {
            uint8_t b[kChunk];
            if (::pread(fd, b, kChunk, (off_t)pos) != (ssize_t)kChunk) return false;
            std::memcpy(h.type, b, 4);
            h.size = get<uint32_t>(b + 4);
            h.pts = get<uint64_t>(b + 8);
            h.seq = get<uint64_t>(b + 16);
            h.zero = get<uint64_t>(b + 24);
            return true;
        }
        bool plausible(const Head &h, uint64_t frameSize)
        {
            if (h.is("VFRM")) return h.size == frameSize;
            if (h.is("AUDS")) return h.size > 0 && h.size <= kAudioMax;
            if (h.is("INDX")) return h.size % 16 == 0;
            return h.is("END ") && h.size == 0;
        }
        /** A plausible header whose payload fits, followed by another one or by the end of the file: two
         *  in a row make a false match inside pixel data very unlikely. The eight reserved bytes, which the
         *  controller writes as zero and does not look at, must be zero: near the end there is no second header. */
        bool chunkOk(int fd, uint64_t pos, uint64_t size, uint64_t frameSize, uint64_t minPts, int depth = 2)
        {
            Head h;
            if (pos + kChunk > size || !readHead(fd, pos, h)) return false;
            if (h.zero || !plausible(h, frameSize) || pos + kChunk + h.size > size) return false;
            if (h.is("INDX") || h.is("END ")) return true;
            if (h.pts > UINT64_MAX - kSecond || h.pts + kSecond < minPts) return false;  // time never runs backwards
            const uint64_t nxt = pos + kChunk + h.size;
            return depth <= 1 || nxt + kChunk > size || chunkOk(fd, nxt, size, frameSize, h.pts, depth - 1);
        }
        /** The next valid chunk after a bad one at `pos`; 0 when nothing valid follows. */
        uint64_t resync(int fd, uint64_t pos, uint64_t size, uint64_t frameSize, uint64_t minPts)
        {
            std::vector<uint8_t> b((4u << 20) + kChunk);
            for (uint64_t p = pos + 1; p + kChunk <= size; p += 4u << 20)
            {
                const ssize_t n = ::pread(fd, b.data(), b.size(), (off_t)p);
                if (n < (ssize_t)kChunk) break;
                for (size_t i = 0; i + 4 <= (size_t)n; ++i)
                {
                    const uint8_t c = b[i];
                    if (c != 'V' && c != 'A' && c != 'I' && c != 'E') continue;
                    if (std::memcmp(&b[i], "VFRM", 4) && std::memcmp(&b[i], "AUDS", 4) && std::memcmp(&b[i], "INDX", 4) && std::memcmp(&b[i], "END ", 4)) continue;
                    if (chunkOk(fd, p + i, size, frameSize, minPts)) return p + i;
                }
            }
            return 0;
        }
        uint64_t sizeOf(int fd) { struct stat st{}; return ::fstat(fd, &st) == 0 ? (uint64_t)st.st_size : 0; }
        /** A shared lock is free: nobody holds the writer's exclusive one. */
        bool writerAlive(int fd)
        {
            if (::flock(fd, LOCK_SH | LOCK_NB) == 0) { ::flock(fd, LOCK_UN); return false; }
            return errno == EWOULDBLOCK;
        }
    }

    bool readArhChunk(int fd, const ArhInfo &info, uint64_t pos, ArhChunk &c)
    {
        Head h{};
        if (!readHead(fd, pos, h) || !plausible(h, info.layout.size) || h.is("INDX") || h.is("END ")) return false;
        c.video = h.is("VFRM");
        c.offset = pos + kChunk;
        c.size = h.size; c.pts = h.pts; c.seq = h.seq;
        return true;
    }
    bool readArhIndex(const std::string &path, const ArhInfo &info, std::vector<std::pair<uint64_t, uint64_t>> &out)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;
        Head h{};
        const uint64_t size = sizeOf(fd);
        bool ok = info.indexOffset >= kHeader && readHead(fd, info.indexOffset, h) && h.is("INDX") && h.size == info.frames * 16 && info.indexOffset + kChunk + h.size <= size;
        std::vector<uint8_t> b(ok ? h.size : 0);
        ok = ok && ::pread(fd, b.data(), b.size(), (off_t)(info.indexOffset + kChunk)) == (ssize_t)b.size();
        ::close(fd);
        out.clear();
        for (size_t i = 0; ok && i < b.size(); i += 16)
        {
            out.push_back({get<uint64_t>(&b[i]), get<uint64_t>(&b[i + 8])});
            ok = out.back().first >= kHeader && out.back().first + kChunk + info.layout.size <= size && (i == 0 || out.back().second >= out[out.size() - 2].second);
        }
        return ok;
    }

    ArhReader::~ArhReader() { if (mFd >= 0) ::close(mFd); }
    bool ArhReader::open(const std::string &path, bool follow, std::string &error)
    {
        mFd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (mFd < 0) { error = sys(path); return false; }
        mFollow = follow;
        ::posix_fadvise(mFd, 0, 0, POSIX_FADV_SEQUENTIAL);
        return readInfo(mFd, path, mInfo, error);
    }
    bool ArhReader::next(ArhChunk &c)
    {
        while (!mDone && !stop)
        {
            const bool alive = mFollow && writerAlive(mFd);
            const uint64_t size = sizeOf(mFd);  // after the lock: a writer that is gone has written everything
            Head h{};
            const bool whole = mPos + kChunk <= size && readHead(mFd, mPos, h);
            if (whole && plausible(h, mInfo.layout.size))
            {
                if (h.is("INDX") || h.is("END ")) { mDone = true; return false; }
                if (mPos + kChunk + h.size <= size)
                {
                    c.video = h.is("VFRM");
                    c.offset = mPos + kChunk;
                    c.size = h.size; c.pts = h.pts; c.seq = h.seq;
                    if (c.video) mLastPts = std::max(mLastPts, h.pts);
                    mPos += kChunk + h.size;
                    mEnd = mPos;
                    return true;
                }
            }
            if (alive) { ::usleep(20000); continue; }
            if (mPos >= size) { mDone = true; return false; }
            const uint64_t nxt = resync(mFd, mPos, size, mInfo.layout.size, mLastPts);
            mDamaged.emplace_back(mPos, nxt ? nxt : size);
            if (!nxt) { mDone = true; return false; }
            mPos = nxt;
        }
        return false;
    }
    bool ArhReader::nextFrame(ArhChunk &c, bool &repeated)
    {
        if (mRepeat == 0)
        {
            do { if (!next(mNext)) return false; } while (!mNext.video);
            if (mHasPrev && mNext.seq > mPrev.seq + 1)
                mRepeat = std::min<uint64_t>(mNext.seq - mPrev.seq - 1, (uint64_t)(mInfo.fps() * 10));
        }
        else if (--mRepeat == 0) { mPrev = c = mNext; repeated = false; return true; }
        if (mRepeat) { c = mPrev; repeated = true; return true; }
        mPrev = c = mNext;
        mHasPrev = true;
        repeated = false;
        return true;
    }
    bool ArhReader::read(const ArhChunk &c, uint8_t *out)
    {
        for (uint64_t at = 0; at < c.size;)
        {
            const ssize_t n = ::pread(mFd, out + at, c.size - at, (off_t)(c.offset + at));
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return false;
            at += (uint64_t)n;
        }
        return true;
    }
    uint64_t ArhReader::estimateFrames() const
    {
        uint8_t h[24];
        if (::pread(mFd, h, sizeof h, 0) == (ssize_t)sizeof h && (get<uint16_t>(h + 6) & 1)) return get<uint64_t>(h + 16);
        double per = (double)(kChunk + mInfo.layout.size);
        if (mInfo.audio.present) per += mInfo.audio.rate * mInfo.audio.frameBytes() / mInfo.fps();
        const uint64_t size = sizeOf(mFd);
        return size <= kHeader ? 0 : (uint64_t)((double)(size - kHeader) / per);
    }

    bool arhBeingWritten(const std::string &path)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;
        const bool alive = writerAlive(fd);
        ::close(fd);
        return alive;
    }

    bool repairArh(const std::string &path, Json &note, std::string &error)
    {
        note = Json();
        const int fd = ::open(path.c_str(), O_RDWR | O_CLOEXEC);
        if (fd < 0) { error = sys(path); return false; }
        struct Close { int fd; ~Close() { ::close(fd); } } closer{fd};
        if (::flock(fd, LOCK_EX | LOCK_NB) != 0) { error = path + " is being written"; return false; }
        ArhReader r;
        if (!r.open(path, false, error)) return false;
        if (r.info().finalized) return true;
        const uint64_t size = sizeOf(fd);
        std::vector<std::pair<uint64_t, uint64_t>> index;
        uint64_t audio = 0;
        ArhChunk c;
        while (r.next(c))
        {
            if (c.video) index.emplace_back(c.offset - kChunk, c.pts);
            else audio += c.size;
        }
        const ArhInfo &i = r.info();
        const uint64_t duration = index.empty() ? 0 : index.back().second + kSecond * (uint64_t)i.fpsD / (uint64_t)i.fpsN;
        char when[40];
        const std::time_t now = std::time(nullptr);
        std::tm tm{};
        std::strftime(when, sizeof when, "%Y-%m-%dT%H:%M:%S%z", ::localtime_r(&now, &tm));
        const auto damage = [&](size_t most) {
            Json d = Json::array();
            for (size_t k = 0; k < r.mDamaged.size() && k < most; ++k)
            {
                Json pair = Json::array();
                pair.push(r.mDamaged[k].first);
                pair.push(r.mDamaged[k].second);
                d.push(pair);
            }
            return d;
        };
        note = Json::object();
        note.set("frames", (uint64_t)index.size()).set("dropped_bytes", size - r.end()).set("damaged", damage(1000)).set("at", std::string(when));
        Json meta = i.meta;
        meta.set("repair", note);
        uint8_t h[kHeader];
        std::string why;
        if (!packHeader(meta, 3, index.size(), audio, duration, r.end(), h, why))
        {
            note.set("damaged", damage(3));
            meta.set("repair", note);
            if (!packHeader(meta, 3, index.size(), audio, duration, r.end(), h, error)) return false;
        }
        return closeFile(fd, r.end(), index, duration, h, error);
    }
}
}
