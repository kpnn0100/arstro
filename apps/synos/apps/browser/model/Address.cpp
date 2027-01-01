#include "Address.h"
#include <algorithm>
#include <cstdio>

namespace arstro
{
namespace browser
{
    static bool begins(const std::string &s, const char *with) { return s.rfind(with, 0) == 0; }
    static std::string lower(std::string s)
    {
        for (char &c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        return s;
    }

    bool isWeb(const std::string &url) { const std::string l = lower(url.substr(0, 8)); return begins(l, "http://") || begins(l, "https://"); }

    std::string percent(const std::string &s)
    {
        std::string out;
        for (unsigned char c : s)
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') out += (char)c;
            else { char b[4]; std::snprintf(b, sizeof b, "%%%02X", c); out += b; }
        return out;
    }

    static std::string authority(const std::string &url)
    {
        const size_t a = url.find("://");
        if (a == std::string::npos) return "";
        std::string h = url.substr(a + 3, url.find_first_of("/?#", a + 3) - a - 3);
        const size_t at = h.rfind('@');  // what stands before an @ is a name, not the place
        return at == std::string::npos ? h : h.substr(at + 1);
    }

    std::string hostOf(const std::string &url)
    {
        std::string h = lower(authority(url));
        if (h.empty() || h[0] != '[') h = h.substr(0, h.find(':'));
        return begins(h, "www.") ? h.substr(4) : h;
    }

    std::string shownAs(const std::string &url)
    {
        if (!isWeb(url)) return "";
        std::string s = begins(lower(url.substr(0, 8)), "https://") ? url.substr(8) : url;
        if (!s.empty() && s.back() == '/' && std::count(s.begin(), s.end(), '/') == (begins(s, "http") ? 3 : 1)) s.pop_back();
        return s;
    }

    Address addressOf(const std::string &typed, const std::string &engine)
    {
        Address a;
        const size_t from = typed.find_first_not_of(" \t\r\n");
        if (from == std::string::npos) return a;
        const std::string s = typed.substr(from, typed.find_last_not_of(" \t\r\n") - from + 1);
        const bool words = std::any_of(s.begin(), s.end(), [](unsigned char c) { return c <= ' '; });
        if (!words && isWeb(s) && !authority(s).empty()) { a.url = s; return a; }
        const std::string host = lower(s.substr(0, s.find_first_of("/?#"))), name = host.substr(0, host.find(':')), port = host.size() > name.size() ? host.substr(name.size() + 1) : "0";
        const size_t dot = name.rfind('.');
        const bool digits = !port.empty() && port.find_first_not_of("0123456789") == std::string::npos;
        const bool letters = std::all_of(name.begin(), name.end(), [](unsigned char c) { return c > 127 || c == '.' || c == '-' || c == '_' || (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z'); });
        const bool number = name.find_first_not_of("0123456789.") == std::string::npos && std::count(name.begin(), name.end(), '.') == 3;
        const std::string last = dot == std::string::npos ? "" : name.substr(dot + 1);
        const bool dotted = last.size() >= 2 && dot > 0 && name.find("..") == std::string::npos && !(last[0] >= '0' && last[0] <= '9');
        if (!words && digits && letters && (number || name == "localhost" || dotted))
        {
            const bool near = number || name == "localhost" || last == "local" || last == "lan";  // such a place seldom has https
            a.url = (near ? "http://" : "https://") + s;
            a.guessed = !near;
            return a;
        }
        a.search = true;
        a.url = engine + percent(s);
        return a;
    }
}
}
