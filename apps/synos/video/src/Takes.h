/*
 *  synos-video — Takes: the library on the disk (R-VIDEO-10). One folder for each take:
 *
 *      <takes>/<name>/take.json            the manifest
 *      <takes>/<name>/<name><suffix>       each variant: .arh  _MAGICYUV.mkv  _FFV1.mkv  .mov  .png ...
 *      <takes>/<name>/thumb.png
 *
 *  The folder's name is the take's name; the manifest stores suffixes, not file names, so a rename that a
 *  power loss cut in half is finished by the next load().
 */
#pragma once
#include "Arh.h"
#include "Timecode.h"
#include <map>

namespace arstro
{
namespace video
{
    struct Variant
    {
        std::string kind;     // raw | magicyuv | ffv1 | h264 | h265 | photo | h264_share | h264_720p | ...
        std::string suffix;
        uint64_t bytes = 0;
        std::string checked;  // "" not checked | "yes" | "failed"
        std::string detail;   // what the check said
    };
    struct Marker { int64_t frame = 0; std::string label; };

    struct Take
    {
        std::string name, dir;
        std::string kind;     // raw | video | photo
        std::string state;    // recording | done | recovered | broken
        std::string created, source, pixels, note, scene, shot;
        double createdUnix = 0;
        int number = 0;       // slate take number, 0 = no slate
        bool good = false;
        int width = 0, height = 0, fpsN = 30, fpsD = 1;
        bool full = false, bt709 = true;
        uint64_t frames = 0, drops = 0;
        bool hasTimecode = false;
        Timecode timecode;
        std::string wantLossless;  // a copy that is still owed: "magicyuv"
        std::vector<Marker> markers;
        std::vector<Variant> variants;
        Json look;            // null, or the look it was seen through
        Json repair;
        // not in the manifest: what the last check in this run of the service allows
        bool dropRaw = false;
        uint64_t checkedFrames = 0;

        double seconds() const { return kind == "photo" ? 0 : (double)frames * fpsD / fpsN; }
        std::string file(const Variant &v) const { return dir + "/" + name + v.suffix; }
        Variant *variant(const std::string &k);
        const Variant *variant(const std::string &k) const { return const_cast<Take *>(this)->variant(k); }
        void put(const Variant &v);
        void drop(const std::string &k);
        uint64_t bytes() const;
        bool save(std::string &error) const;
    };

    class Library
    {
    public:
        /** Read every take under `dir`. Nothing is changed but half-finished renames and *.part files. */
        void load(const std::string &dir);
        const std::string &dir() const { return mDir; }
        std::vector<std::shared_ptr<Take>> &takes() { return mTakes; }  // oldest first
        std::shared_ptr<Take> find(const std::string &name) const;
        /** A new folder. `base` gets _2, _3, ... when it is taken. */
        std::shared_ptr<Take> create(const std::string &base, std::string &error);
        bool rename(Take &t, const std::string &to, std::string &error);
        bool remove(const std::string &name, std::string &error);
        /** One row for each file, columns DaVinci Resolve reads as clip metadata (GAL-13). */
        std::string csv() const;

    private:
        std::string mDir;
        std::vector<std::shared_ptr<Take>> mTakes;
    };
    /** Letters, digits, . _ - and space; not starting with a dot. */
    bool goodTakeName(const std::string &n);
    uint64_t fileBytes(const std::string &path);
}
}
