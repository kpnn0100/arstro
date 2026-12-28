#include "Takes.h"
#include "svc/Paths.h"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <filesystem>
#include <sys/stat.h>
#include <unistd.h>

namespace arstro
{
namespace video
{
    uint64_t fileBytes(const std::string &path) { struct stat st{}; return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode) ? (uint64_t)st.st_size : 0; }
    static bool isFile(const std::string &path) { struct stat st{}; return ::stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode); }
    bool goodTakeName(const std::string &n)
    {
        if (n.empty() || n.size() > 100 || n[0] == '.' || n[0] == ' ' || n[0] == '-' || n.back() == ' ') return false;
        for (const char c : n) if (!(isalnum((unsigned char)c) || std::strchr("._- ", c)) || !c) return false;
        return true;
    }

    Variant *Take::variant(const std::string &k)
    {
        for (Variant &v : variants) if (v.kind == k) return &v;
        return nullptr;
    }
    void Take::put(const Variant &v) { if (Variant *w = variant(v.kind)) *w = v; else variants.push_back(v); }
    void Take::drop(const std::string &k) { variants.erase(std::remove_if(variants.begin(), variants.end(), [&](const Variant &v) { return v.kind == k; }), variants.end()); }
    uint64_t Take::bytes() const { uint64_t n = 0; for (const Variant &v : variants) n += v.bytes; return n; }

    bool Take::save(std::string &error) const
    {
        Json j = Json::object(), vs = Json::array(), ms = Json::array();
        for (const Variant &v : variants)
        {
            Json o = Json::object();
            o.set("kind", v.kind).set("suffix", v.suffix).set("bytes", v.bytes).set("checked", v.checked).set("detail", v.detail);
            vs.push(o);
        }
        for (const Marker &m : markers)
        {
            Json o = Json::object();
            o.set("frame", m.frame).set("tc", hasTimecode ? timecode.plus(m.frame).label() : "").set("label", m.label);
            ms.push(o);
        }
        Json slate = Json::object();
        slate.set("scene", scene).set("shot", shot).set("take", number);
        j.set("format", "synos take").set("version", 1).set("name", name).set("kind", kind).set("state", state).set("created", created).set("created_unix", createdUnix)
            .set("source", source).set("width", width).set("height", height).set("fps_n", fpsN).set("fps_d", fpsD).set("pixels", pixels)
            .set("full_range", full).set("bt709", bt709).set("frames", frames).set("drops", drops)
            .set("timecode", hasTimecode ? timecode.json(createdUnix) : Json()).set("slate", slate).set("good", good).set("note", note)
            .set("markers", ms).set("want_lossless", wantLossless).set("look", look).set("repair", repair).set("variants", vs);
        return writeFileAtomic(dir + "/take.json", j.dump(true), error);
    }
    static bool read(const std::string &dir, const std::string &name, Take &t)
    {
        std::string text, why;
        Json j;
        t.name = name;
        t.dir = dir;
        if (!readFile(dir + "/take.json", text) || !Json::parse(text, j, why) || j["format"].text() != "synos take") return false;
        t.kind = j["kind"].text(); t.state = j["state"].text(); t.created = j["created"].text(); t.createdUnix = j["created_unix"].number();
        t.source = j["source"].text(); t.width = (int)j["width"].integer(); t.height = (int)j["height"].integer();
        t.fpsN = (int)std::max<int64_t>(1, j["fps_n"].integer(30)); t.fpsD = (int)std::max<int64_t>(1, j["fps_d"].integer(1));
        t.pixels = j["pixels"].text(); t.full = j["full_range"].flag(); t.bt709 = j["bt709"].flag();
        t.frames = (uint64_t)j["frames"].integer(); t.drops = (uint64_t)j["drops"].integer();
        t.hasTimecode = Timecode::fromJson(j["timecode"], t.timecode);
        t.scene = j["slate"]["scene"].text(); t.shot = j["slate"]["shot"].text(); t.number = (int)j["slate"]["take"].integer();
        t.good = j["good"].flag(); t.note = j["note"].text(); t.wantLossless = j["want_lossless"].text(); t.look = j["look"]; t.repair = j["repair"];
        for (const Json &m : j["markers"].items()) t.markers.push_back({m["frame"].integer(), m["label"].text()});
        for (const Json &v : j["variants"].items()) t.variants.push_back({v["kind"].text(), v["suffix"].text(), (uint64_t)v["bytes"].integer(), v["checked"].text(), v["detail"].text()});
        return true;
    }

    static std::vector<std::string> names(const std::string &dir)
    {
        std::vector<std::string> v;
        if (DIR *d = ::opendir(dir.c_str()))
        {
            while (const dirent *e = ::readdir(d)) if (e->d_name[0] != '.') v.push_back(e->d_name);
            ::closedir(d);
        }
        std::sort(v.begin(), v.end());
        return v;
    }
    static bool endsWith(const std::string &s, const std::string &e) { return s.size() >= e.size() && s.compare(s.size() - e.size(), e.size(), e) == 0; }

    void Library::load(const std::string &dir)
    {
        mDir = dir;
        mTakes.clear();
        for (const std::string &n : names(dir))
        {
            auto t = std::make_shared<Take>();
            if (!goodTakeName(n) || !read(dir + "/" + n, n, *t)) continue;  // somebody else's folder
            const std::vector<std::string> files = names(t->dir);
            for (const std::string &f : files) if (endsWith(f, ".part") || endsWith(f, ".new")) ::unlink((t->dir + "/" + f).c_str());
            for (size_t i = 0; i < t->variants.size();)
            {
                Variant &v = t->variants[i];
                if (!isFile(t->file(v)))  // a rename that was cut in half
                    for (const std::string &f : files)
                    {
                        // "_FFV1.mkv" must not take "x.mkv", nor ".mkv" take "x_FFV1.mkv"
                        bool others = false;
                        for (const Variant &o : t->variants) others = others || (o.suffix.size() > v.suffix.size() && endsWith(f, o.suffix));
                        if (!others && endsWith(f, v.suffix)) { (void)!::rename((t->dir + "/" + f).c_str(), t->file(v).c_str()); break; }
                    }
                if (!isFile(t->file(v))) { t->variants.erase(t->variants.begin() + (long)i); continue; }
                v.bytes = fileBytes(t->file(v));
                ++i;
            }
            mTakes.push_back(t);
        }
        std::stable_sort(mTakes.begin(), mTakes.end(), [](const auto &a, const auto &b) { return a->createdUnix < b->createdUnix; });
    }
    std::shared_ptr<Take> Library::find(const std::string &name) const
    {
        for (const auto &t : mTakes) if (t->name == name) return t;
        return nullptr;
    }
    std::shared_ptr<Take> Library::create(const std::string &base, std::string &error)
    {
        if (!svc::makeDirs(mDir, error)) return nullptr;
        for (int i = 1; i < 1000; ++i)
        {
            const std::string n = i == 1 ? base : base + "_" + std::to_string(i);
            if (::mkdir((mDir + "/" + n).c_str(), 0755) == 0)
            {
                auto t = std::make_shared<Take>();
                t->name = n;
                t->dir = mDir + "/" + n;
                mTakes.push_back(t);
                return t;
            }
            if (errno != EEXIST) break;
        }
        error = "cannot make a folder in " + mDir + ": " + std::strerror(errno);
        return nullptr;
    }
    bool Library::rename(Take &t, const std::string &to, std::string &error)
    {
        const std::string dir = mDir + "/" + to;
        struct stat st{};
        if (::lstat(dir.c_str(), &st) == 0) { error = "there is a take '" + to + "' already"; return false; }
        if (::rename(t.dir.c_str(), dir.c_str()) != 0) { error = std::string("cannot rename the take: ") + std::strerror(errno); return false; }
        const std::string was = t.name;
        t.name = to;
        t.dir = dir;
        for (const Variant &v : t.variants) (void)!::rename((dir + "/" + was + v.suffix).c_str(), t.file(v).c_str());
        return t.save(error);
    }
    bool Library::remove(const std::string &name, std::string &error)
    {
        const auto t = find(name);
        if (!t) { error = "there is no take '" + name + "'"; return false; }
        std::error_code e;
        std::filesystem::remove_all(t->dir, e);
        if (e) { error = "cannot remove " + t->dir + ": " + e.message(); return false; }
        mTakes.erase(std::find(mTakes.begin(), mTakes.end(), t));
        return true;
    }

    std::string Library::csv() const
    {
        const auto cell = [](std::string s) {
            // a spreadsheet must not run what somebody typed as a note
            if (!s.empty() && std::strchr("=+-@", s[0])) s.insert(0, "'");
            if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
            std::string o = "\"";
            for (const char c : s) { if (c == '"') o += '"'; o += c; }
            return o + "\"";
        };
        std::string o = "File Name,Clip Directory,Scene,Shot,Take,Good Take,Comments,Start TC,End TC,Duration TC,FPS,Resolution,Format,Checked,Markers,Dropped Frames,Date Recorded\r\n";
        for (const auto &t : mTakes)
        {
            std::string marks;
            for (const Marker &m : t->markers) marks += (marks.empty() ? "" : "; ") + (t->hasTimecode ? t->timecode.plus(m.frame).label() : std::to_string(m.frame)) + (m.label.empty() ? "" : " " + m.label);
            const Timecode dur{(int64_t)t->frames, t->fpsN, t->fpsD};
            for (const Variant &v : t->variants)
            {
                const std::vector<std::string> row = {
                    t->name + v.suffix, t->dir, t->scene, t->shot, t->number ? std::to_string(t->number) : "", t->good ? "1" : "0", t->note,
                    t->hasTimecode ? t->timecode.label() : "", t->hasTimecode ? t->timecode.plus((int64_t)t->frames).label() : "", dur.label(),
                    rateText(t->fpsN, t->fpsD), std::to_string(t->width) + "x" + std::to_string(t->height), v.kind, v.checked == "yes" ? "yes" : "", marks,
                    std::to_string(t->drops), t->created};
                for (size_t i = 0; i < row.size(); ++i) o += (i ? "," : "") + cell(row[i]);
                o += "\r\n";
            }
        }
        return o;
    }
}
}
