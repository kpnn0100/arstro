#include "Json.h"
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <locale>
#include <sstream>
#include <unistd.h>

namespace arstro
{
namespace video
{
    Json::Json(double v) : mKind(Kind::Number)
    {
        if (!std::isfinite(v)) { mKind = Kind::Null; return; }
        std::ostringstream o;
        o.imbue(std::locale::classic());
        o.precision(12);
        o << v;
        mText = o.str();
    }
    int64_t Json::integer(int64_t otherwise) const
    {
        if (mKind != Kind::Number) return otherwise;
        if (mText.find_first_of(".eE") != std::string::npos) return (int64_t)number((double)otherwise);
        return (int64_t)(mText[0] == '-' ? std::strtoll(mText.c_str(), nullptr, 10)
                                         : (long long)std::strtoull(mText.c_str(), nullptr, 10));
    }
    double Json::number(double otherwise) const
    {
        if (mKind != Kind::Number) return otherwise;
        std::istringstream i(mText);
        i.imbue(std::locale::classic());
        double v = otherwise;
        i >> v;
        return v;
    }
    const Json &Json::operator[](const std::string &key) const
    {
        static const Json none;
        for (size_t i = 0; i < mKeys.size(); ++i)
            if (mKeys[i] == key) return mItems[i];
        return none;
    }
    Json &Json::set(const std::string &key, Json v)
    {
        if (mKind != Kind::Object) { *this = object(); }
        for (size_t i = 0; i < mKeys.size(); ++i)
            if (mKeys[i] == key) { mItems[i] = std::move(v); return *this; }
        mKeys.push_back(key);
        mItems.push_back(std::move(v));
        return *this;
    }
    void Json::erase(const std::string &key)
    {
        for (size_t i = 0; i < mKeys.size(); ++i)
            if (mKeys[i] == key)
            {
                mKeys.erase(mKeys.begin() + (long)i);
                mItems.erase(mItems.begin() + (long)i);
                return;
            }
    }

    static void quote(std::string &o, const std::string &s)
    {
        o += '"';
        for (const char c : s)
        {
            if (c == '"' || c == '\\') { o += '\\'; o += c; }
            else if (c == '\n') o += "\\n";
            else if (c == '\r') o += "\\r";
            else if (c == '\t') o += "\\t";
            else if ((unsigned char)c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
            else o += c;
        }
        o += '"';
    }
    void Json::write(std::string &o, int indent) const
    {
        const bool pretty = indent >= 0;
        const auto newline = [&](int n) { if (pretty) { o += '\n'; o.append((size_t)n * 2, ' '); } };
        switch (mKind)
        {
        case Kind::Null: o += "null"; return;
        case Kind::Bool: case Kind::Number: o += mText; return;
        case Kind::String: quote(o, mText); return;
        case Kind::Array: case Kind::Object: break;
        }
        const bool obj = mKind == Kind::Object;
        o += obj ? '{' : '[';
        for (size_t i = 0; i < mItems.size(); ++i)
        {
            if (i) o += ',';
            newline(indent + 1);
            if (obj) { quote(o, mKeys[i]); o += pretty ? ": " : ":"; }
            mItems[i].write(o, pretty ? indent + 1 : -1);
        }
        if (!mItems.empty()) newline(indent);
        o += obj ? '}' : ']';
    }
    std::string Json::dump(bool pretty) const
    {
        std::string o;
        write(o, pretty ? 0 : -1);
        if (pretty) o += '\n';
        return o;
    }

    namespace
    {
        struct Parser
        {
            const std::string &s;
            size_t at = 0;
            std::string error;
            bool fail(const char *why) { if (error.empty()) error = std::string(why) + " at byte " + std::to_string(at); return false; }
            void space() { while (at < s.size() && std::strchr(" \t\r\n", s[at])) ++at; }
            static void utf8(std::string &o, unsigned c)
            {
                if (c < 0x80) o += (char)c;
                else if (c < 0x800) { o += (char)(0xC0 | c >> 6); o += (char)(0x80 | (c & 63)); }
                else if (c < 0x10000) { o += (char)(0xE0 | c >> 12); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
                else { o += (char)(0xF0 | c >> 18); o += (char)(0x80 | (c >> 12 & 63)); o += (char)(0x80 | (c >> 6 & 63)); o += (char)(0x80 | (c & 63)); }
            }
            bool hex4(unsigned &v)
            {
                if (at + 4 > s.size()) return fail("a short \\u");
                v = 0;
                for (int i = 0; i < 4; ++i)
                {
                    const char c = s[at++];
                    if (!std::isxdigit((unsigned char)c)) return fail("a wrong \\u");
                    v = v * 16 + (unsigned)(c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0);
                }
                return true;
            }
            bool str(std::string &o)
            {
                ++at;
                while (at < s.size() && s[at] != '"')
                {
                    if (s[at] != '\\') { o += s[at++]; continue; }
                    if (++at >= s.size()) break;
                    const char c = s[at++];
                    unsigned v = 0, low = 0;
                    switch (c)
                    {
                    case 'n': o += '\n'; break;
                    case 'r': o += '\r'; break;
                    case 't': o += '\t'; break;
                    case 'b': o += '\b'; break;
                    case 'f': o += '\f'; break;
                    case 'u':
                        if (!hex4(v)) return false;
                        if (v >= 0xD800 && v < 0xDC00 && at + 1 < s.size() && s[at] == '\\' && s[at + 1] == 'u')
                        {
                            at += 2;
                            if (!hex4(low)) return false;
                            v = 0x10000 + ((v - 0xD800) << 10) + (low - 0xDC00);
                        }
                        utf8(o, v);
                        break;
                    case '"': case '\\': case '/': o += c; break;
                    default: return fail("an unknown escape");
                    }
                }
                if (at >= s.size()) return fail("an open string");
                ++at;
                return true;
            }
            bool value(Json &out, int depth)
            {
                if (depth > 64) return fail("too deep");
                space();
                if (at >= s.size()) return fail("an unexpected end");
                const char c = s[at];
                if (c == '"') { std::string t; if (!str(t)) return false; out = Json(t); return true; }
                if (c == '{' || c == '[')
                {
                    const bool obj = c == '{';
                    const char end = obj ? '}' : ']';
                    out = obj ? Json::object() : Json::array();
                    ++at;
                    space();
                    if (at < s.size() && s[at] == end) { ++at; return true; }
                    for (;;)
                    {
                        std::string key;
                        if (obj)
                        {
                            space();
                            if (at >= s.size() || s[at] != '"') return fail("a key was expected");
                            if (!str(key)) return false;
                            space();
                            if (at >= s.size() || s[at] != ':') return fail("':' was expected");
                            ++at;
                        }
                        Json v;
                        if (!value(v, depth + 1)) return false;
                        if (obj) out.set(key, std::move(v)); else out.push(std::move(v));
                        space();
                        if (at < s.size() && s[at] == ',') { ++at; continue; }
                        if (at < s.size() && s[at] == end) { ++at; return true; }
                        return fail("',' or the end was expected");
                    }
                }
                const size_t from = at;
                while (at < s.size() && !std::strchr(",]} \t\r\n", s[at])) ++at;
                const std::string w = s.substr(from, at - from);
                if (w == "true" || w == "false") { out = Json(w == "true"); return true; }
                if (w == "null") { out = Json(); return true; }
                if (w.empty() || w.find_first_not_of("0123456789+-.eE") != std::string::npos) { at = from; return fail("not a value"); }
                if (w.find_first_of(".eE") == std::string::npos)
                    out = w[0] == '-' ? Json((int64_t)std::strtoll(w.c_str(), nullptr, 10)) : Json((uint64_t)std::strtoull(w.c_str(), nullptr, 10));
                else
                {
                    std::istringstream i(w);
                    i.imbue(std::locale::classic());
                    double d = 0;
                    i >> d;
                    out = Json(d);
                }
                return true;
            }
        };
    }
    bool Json::parse(const std::string &text, Json &out, std::string &error)
    {
        Parser p{text, 0, {}};
        if (p.value(out, 0))
        {
            p.space();
            if (p.at == text.size()) return true;
            p.fail("something after the end");
        }
        error = p.error;
        return false;
    }

    bool readFile(const std::string &path, std::string &out)
    {
        const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0) return false;
        out.clear();
        char b[65536];
        ssize_t n;
        while ((n = ::read(fd, b, sizeof b)) > 0) out.append(b, (size_t)n);
        ::close(fd);
        return n == 0;
    }
    bool writeFileAtomic(const std::string &path, const std::string &data, std::string &error)
    {
        const std::string part = path + ".new";
        const auto failed = [&](int fd) {
            error = "cannot write " + path + ": " + std::strerror(errno);
            if (fd >= 0) ::close(fd);
            ::unlink(part.c_str());
            return false;
        };
        const int fd = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
        if (fd < 0) return failed(-1);
        for (size_t at = 0; at < data.size();)
        {
            const ssize_t n = ::write(fd, data.data() + at, data.size() - at);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) return failed(fd);
            at += (size_t)n;
        }
        if (::fsync(fd) != 0) return failed(fd);
        ::close(fd);
        if (::rename(part.c_str(), path.c_str()) != 0) return failed(-1);
        return true;
    }
}
}
