/*
 *  synos — TextEdit: one line of text, a caret and a selection (R-TEXT-1, R-TEXT-3).
 *
 *  Pure and header-only, because both ends need the same answers: the kit's text field in an app's
 *  process, and the service for the text a dialog asks for. No toolkit, no clock, no display.
 *
 *  Offsets are bytes into UTF-8 and always stand between two STEPS. A step is what the eye calls one
 *  letter: a code point with the combining marks after it. So neither the caret nor backspace can
 *  leave a mark without its letter, whichever way the text was composed.
 */
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>

namespace arstro
{
namespace text
{
    /** Terminal: a program reads the keys. Every key of a keyboard is its own, by name, and the field holds no text. */
    enum class Kind { Plain, Password, Number, Email, Url, Terminal };
    enum class Enter { Done, Next, Search, Go };

    inline const char *kindName(Kind k)
    {
        static const char *n[] = {"plain", "password", "number", "email", "url", "terminal"};
        return n[(int)k];
    }
    inline const char *enterName(Enter e)
    {
        static const char *n[] = {"done", "next", "search", "go"};
        return n[(int)e];
    }
    inline bool kindFrom(const std::string &s, Kind &out)
    {
        for (int i = 0; i < 6; ++i)
            if (s == kindName((Kind)i)) { out = (Kind)i; return true; }
        return false;
    }
    inline bool enterFrom(const std::string &s, Enter &out)
    {
        for (int i = 0; i < 4; ++i)
            if (s == enterName((Enter)i)) { out = (Enter)i; return true; }
        return false;
    }

    /** A key that a terminal takes: any of ctrl-, alt-, shift- before a named key or, after ctrl- or alt-,
     *  before one letter: "ctrl-c", "alt-left", "shift-tab", "f5". */
    inline bool isTerminalKey(std::string name)
    {
        bool held = false;
        for (bool more = true; more;)
        {
            more = false;
            for (const char *m : {"ctrl-", "alt-", "shift-"})
            {
                const std::string s = m;
                if (name.size() <= s.size() || name.compare(0, s.size(), s) != 0) continue;
                held = held || s != "shift-";
                name.erase(0, s.size());
                more = true;
            }
        }
        for (const char *k : {"enter", "tab", "backspace", "delete", "insert", "escape", "left", "right", "up", "down", "home", "end", "page-up", "page-down", "space",
                              "f1", "f2", "f3", "f4", "f5", "f6", "f7", "f8", "f9", "f10", "f11", "f12"})
            if (name == k) return true;
        return held && name.size() == 1 && name[0] > ' ' && name[0] < 0x7F;
    }

    /** The code point at `i` and its length in bytes; length 0 = not UTF-8 there. */
    inline uint32_t decode(const std::string &s, size_t i, size_t &len)
    {
        const auto at = [&](size_t k) { return k < s.size() ? (uint8_t)s[k] : 0u; };
        const uint32_t b = at(i);
        len = b < 0x80 ? 1 : b >= 0xC2 && b < 0xE0 ? 2 : b >= 0xE0 && b < 0xF0 ? 3 : b >= 0xF0 && b < 0xF5 ? 4 : 0;
        if (len <= 1) return b;
        uint32_t cp = b & (0xFFu >> (len + 1));
        for (size_t k = 1; k < len; ++k)
        {
            if ((at(i + k) & 0xC0) != 0x80) { len = 0; return 0; }
            cp = cp << 6 | (at(i + k) & 0x3F);
        }
        if ((len == 3 && (cp < 0x800 || (cp >= 0xD800 && cp < 0xE000))) || (len == 4 && (cp < 0x10000 || cp > 0x10FFFF))) len = 0;
        return cp;
    }

    inline void encode(uint32_t cp, std::string &out)
    {
        if (cp < 0x80) out += (char)cp;
        else if (cp < 0x800) { out += (char)(0xC0 | cp >> 6); out += (char)(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { out += (char)(0xE0 | cp >> 12); out += (char)(0x80 | (cp >> 6 & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
        else { out += (char)(0xF0 | cp >> 18); out += (char)(0x80 | (cp >> 12 & 0x3F)); out += (char)(0x80 | (cp >> 6 & 0x3F)); out += (char)(0x80 | (cp & 0x3F)); }
    }

    /** Does it belong to the letter before it? Combining marks, variation selectors, skin tones. */
    inline bool isMark(uint32_t c)
    {
        return (c >= 0x300 && c < 0x370) || (c >= 0x1AB0 && c < 0x1B00) || (c >= 0x1DC0 && c < 0x1E00) || (c >= 0x20D0 && c < 0x2100) ||
               (c >= 0xFE00 && c < 0xFE10) || (c >= 0xFE20 && c < 0xFE30) || (c >= 0x1F3FB && c < 0x1F400) || c == 0x200D;
    }

    /** Valid UTF-8 with no control character: what is not is left out. */
    inline std::string clean(const std::string &s)
    {
        std::string out;
        for (size_t i = 0, n = 0; i < s.size(); i += n ? n : 1)
        {
            const uint32_t c = decode(s, i, n);
            if (n && c >= 0x20 && !(c >= 0x7F && c < 0xA0) && c != 0x2028 && c != 0x2029) out.append(s, i, n);
        }
        return out;
    }

    /** Code points, which is what a longest length counts. `s` is clean. */
    inline int count(const std::string &s)
    {
        int n = 0;
        for (char c : s) n += ((uint8_t)c & 0xC0) != 0x80;
        return n;
    }

    /** The end of the step that starts at `i`. */
    inline size_t stepAfter(const std::string &s, size_t i)
    {
        size_t n = 0;
        uint32_t c = 0;
        if (i >= s.size()) return s.size();
        do
        {
            c = decode(s, i, n);
            i += n ? n : 1;
            const uint32_t next = i < s.size() ? decode(s, i, n) : 0;
            if (!isMark(next) && c != 0x200D) break;  // a joiner takes the next one with it
        } while (i < s.size());
        return std::min(i, s.size());
    }
    /** The start of the step that ends at `i`. */
    inline size_t stepBefore(const std::string &s, size_t i)
    {
        size_t at = 0;
        for (size_t p = 0; p < i; p = stepAfter(s, p)) at = p;
        return at;
    }

    struct TextEdit
    {
        std::string text;
        size_t anchor = 0, caret = 0;  // equal = no selection
        Kind kind = Kind::Plain;
        int maxLength = 0;             // code points; 0 = as long as you like

        size_t from() const { return std::min(anchor, caret); }
        size_t to() const { return std::max(anchor, caret); }
        bool selected() const { return anchor != caret; }
        int length() const { return count(text); }

        /** From the program: everything replaced, caret at the end. */
        void set(const std::string &s)
        {
            text.clear();
            anchor = caret = 0;
            insert(s);
        }

        /** Typed text replaces the selection. False: nothing in it fits here, and nothing changed. */
        bool insert(const std::string &typed)
        {
            std::string in = clean(typed);
            if (kind == Kind::Email || kind == Kind::Url || kind == Kind::Number) in.erase(std::remove(in.begin(), in.end(), ' '), in.end());
            const std::string left = text.substr(0, from()), right = text.substr(to());
            if (maxLength > 0)
            {
                const int room = maxLength - count(left) - count(right);
                while (count(in) > room && !in.empty()) in.erase(stepBefore(in, in.size()));
            }
            if (in.empty() || (kind == Kind::Number && !isNumber(left + in + right))) return false;
            text = left + in + right;
            anchor = caret = onStep(left.size() + in.size());
            return true;
        }

        /** An editing key by name. True when the text changed; `known` when it is one of ours. */
        bool key(std::string name, bool &known)
        {
            known = true;
            const bool extend = name.compare(0, 6, "shift-") == 0;
            if (extend) name.erase(0, 6);
            const auto go = [&](size_t to) { caret = to; if (!extend) anchor = to; return false; };
            if (name == "left") return go(selected() && !extend ? from() : stepBefore(text, caret));
            if (name == "right") return go(selected() && !extend ? to() : stepAfter(text, caret));
            if (name == "home") return go(0);
            if (name == "end") return go(text.size());
            if (name == "select-all" && !extend) { anchor = 0; caret = text.size(); return false; }
            if ((name == "backspace" || name == "delete") && !extend)
            {
                if (!selected()) (name == "delete" ? caret : anchor) = name == "delete" ? stepAfter(text, caret) : stepBefore(text, caret);
                if (!selected()) return false;
                const size_t at = from();
                text.erase(at, to() - at);
                anchor = caret = onStep(at);
                return true;
            }
            known = false;
            return false;
        }

        void select(size_t a, size_t c) { anchor = onStep(a); caret = onStep(c); }

    private:
        /** The nearest step end at or before `i`: joining two pieces can make one step of two. */
        size_t onStep(size_t i) const
        {
            size_t p = 0;
            while (p < text.size() && stepAfter(text, p) <= i) p = stepAfter(text, p);
            return p;
        }
        static bool isNumber(const std::string &s)
        {
            bool dot = false;
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] == '-' && i == 0) continue;
                if (s[i] == '.' && !dot) { dot = true; continue; }
                if (s[i] < '0' || s[i] > '9') return false;
            }
            return true;
        }
    };
}
}
