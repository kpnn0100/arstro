/* synos.browser — Places: where one has been, the favourites and the open tabs, in files of the user's own (R-WEB-8). */
#pragma once
#include <string>
#include <vector>

namespace arstro
{
namespace browser
{
    struct Place
    {
        std::string url, title;
        long long when = 0;
        int times = 0;
        bool favourite = false;
    };

    class Places
    {
    public:
        static constexpr size_t kMost = 400;
        explicit Places(std::string dir) : mDir(std::move(dir)) { load(); }
        void seen(const std::string &url, const std::string &title, long long when);
        void named(const std::string &url, const std::string &title);
        void setFavourite(const std::string &url, const std::string &title, bool on);
        bool favourite(const std::string &url) const;
        std::vector<Place> favourites() const;
        /** The latest first; or, with words, the ones that hold them all: the most used first. */
        std::vector<Place> find(const std::string &words, size_t most) const;
        void clearSeen();  // the favourites stay
        /** The tabs: one address a line, the open one marked. */
        void saveTabs(const std::vector<std::string> &urls, size_t open) const;
        std::vector<std::string> tabs(size_t &open) const;

    private:
        void load();
        void save() const;
        void write(const std::string &name, const std::string &text) const;
        Place *at(const std::string &url);
        std::string mDir;
        std::vector<Place> mAll;
    };
}
}
