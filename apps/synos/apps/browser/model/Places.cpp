#include "Places.h"
#include "Address.h"
#include <algorithm>
#include <cstdio>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace arstro
{
namespace browser
{
    static std::string clean(std::string s, size_t most)
    {
        for (char &c : s) if ((unsigned char)c < 32) c = ' ';
        if (s.size() > most) { s.resize(most); while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) s.pop_back(); if (!s.empty() && (unsigned char)s.back() >= 0xC0) s.pop_back(); }
        return s;
    }
    static std::string small(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32); return s; }

    void Places::load()
    {
        std::ifstream in(mDir + "/places");
        for (std::string l; std::getline(in, l);)
        {
            std::istringstream f(l);
            std::string when, times, fav;
            Place p;
            if (!std::getline(f, when, '\t') || !std::getline(f, times, '\t') || !std::getline(f, fav, '\t') || !std::getline(f, p.url, '\t') || !isWeb(p.url)) continue;
            std::getline(f, p.title, '\t');
            p.when = std::atoll(when.c_str());
            p.times = std::atoi(times.c_str());
            p.favourite = fav == "1";
            mAll.push_back(p);
        }
    }

    void Places::write(const std::string &name, const std::string &text) const
    {
        std::error_code e;
        std::filesystem::create_directories(mDir, e);
        std::filesystem::permissions(mDir, std::filesystem::perms::owner_all, e);
        const std::string to = mDir + "/" + name, tmp = to + ".new";
        const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (fd < 0) return;
        const bool whole = ::write(fd, text.data(), text.size()) == (ssize_t)text.size();
        ::close(fd);
        if (whole) std::rename(tmp.c_str(), to.c_str());
        else ::unlink(tmp.c_str());
    }

    void Places::save() const
    {
        std::ostringstream o;
        for (const Place &p : mAll) o << p.when << '\t' << p.times << '\t' << (p.favourite ? 1 : 0) << '\t' << p.url << '\t' << p.title << '\n';
        write("places", o.str());
    }

    Place *Places::at(const std::string &url)
    {
        for (Place &p : mAll) if (p.url == url) return &p;
        return nullptr;
    }

    void Places::seen(const std::string &url, const std::string &title, long long when)
    {
        if (!isWeb(url) || url.size() > 2000) return;
        Place *p = at(url);
        if (!p) { mAll.push_back({url, "", 0, 0, false}); p = &mAll.back(); }
        p->when = when;
        ++p->times;
        if (!title.empty()) p->title = clean(title, 200);
        while (mAll.size() > kMost)
        {
            auto old = mAll.end();
            for (auto i = mAll.begin(); i != mAll.end(); ++i) if (!i->favourite && (old == mAll.end() || i->when < old->when)) old = i;
            if (old == mAll.end()) break;
            mAll.erase(old);
        }
        save();
    }

    void Places::named(const std::string &url, const std::string &title)
    {
        Place *p = at(url);
        const std::string t = clean(title, 200);
        if (!p || t.empty() || p->title == t) return;
        p->title = t;
        save();
    }

    void Places::setFavourite(const std::string &url, const std::string &title, bool on)
    {
        if (!isWeb(url)) return;
        Place *p = at(url);
        if (!p) { mAll.push_back({url, clean(title, 200), 0, 0, false}); p = &mAll.back(); }
        p->favourite = on;
        save();
    }

    bool Places::favourite(const std::string &url) const
    {
        return std::any_of(mAll.begin(), mAll.end(), [&](const Place &p) { return p.url == url && p.favourite; });
    }

    std::vector<Place> Places::favourites() const
    {
        std::vector<Place> v;
        for (const Place &p : mAll) if (p.favourite) v.push_back(p);
        return v;
    }

    std::vector<Place> Places::find(const std::string &words, size_t most) const
    {
        std::vector<std::string> all;
        std::istringstream in(small(words));
        for (std::string w; in >> w;) all.push_back(w);
        std::vector<Place> v;
        for (const Place &p : mAll)
        {
            const std::string hay = small(p.url + " " + p.title);
            if ((p.when || p.favourite) && std::all_of(all.begin(), all.end(), [&](const std::string &w) { return hay.find(w) != std::string::npos; })) v.push_back(p);
        }
        std::stable_sort(v.begin(), v.end(), [&](const Place &a, const Place &b) { return !all.empty() && a.times != b.times ? a.times > b.times : a.when > b.when; });
        if (v.size() > most) v.resize(most);
        return v;
    }

    void Places::clearSeen()
    {
        mAll.erase(std::remove_if(mAll.begin(), mAll.end(), [](const Place &p) { return !p.favourite; }), mAll.end());
        for (Place &p : mAll) { p.when = 0; p.times = 0; }
        save();
    }

    void Places::saveTabs(const std::vector<std::string> &urls, size_t open) const
    {
        std::string s;
        for (size_t i = 0; i < urls.size(); ++i) if (isWeb(urls[i])) s += (i == open ? "*" : " ") + urls[i] + "\n";
        write("tabs", s);
    }

    std::vector<std::string> Places::tabs(size_t &open) const
    {
        std::vector<std::string> v;
        open = 0;
        std::ifstream in(mDir + "/tabs");
        for (std::string l; std::getline(in, l) && v.size() < 50;)
            if (l.size() > 1 && isWeb(l.substr(1))) { if (l[0] == '*') open = v.size(); v.push_back(l.substr(1)); }
        return v;
    }
}
}
