#include "Keys.h"
#include <cstdlib>

namespace arstro
{
namespace terminal
{
    std::string takeHeld(std::string name, Held &held)
    {
        for (bool more = true; more;)
        {
            more = false;
            const auto take = [&](const char *word, bool &on) {
                const std::string w = word;
                if (name.size() > w.size() && name.compare(0, w.size(), w) == 0) { name.erase(0, w.size()); on = more = true; }
            };
            take("ctrl-", held.ctrl);
            take("alt-", held.alt);
            take("shift-", held.shift);
        }
        return name;
    }

    std::string bytesFor(const std::string &key, const Held &h, bool cursorKeys)
    {
        const std::string esc = "\x1b", alt = h.alt ? esc : "";
        const int m = 1 + (h.shift ? 1 : 0) + (h.alt ? 2 : 0) + (h.ctrl ? 4 : 0);
        const auto letter = [&](char c) { return m > 1 ? esc + "[1;" + std::to_string(m) + c : esc + (cursorKeys ? "O" : "[") + c; };
        const auto tilde = [&](int n) { return esc + "[" + std::to_string(n) + (m > 1 ? ";" + std::to_string(m) : "") + "~"; };
        if (key == "enter") return alt + "\r";
        if (key == "tab") return h.shift ? esc + "[Z" : alt + "\t";
        if (key == "backspace") return alt + (h.ctrl ? "\x08" : "\x7f");
        if (key == "escape") return alt + esc;
        if (key == "space") return alt + (h.ctrl ? std::string(1, '\0') : " ");
        if (key == "up") return letter('A');
        if (key == "down") return letter('B');
        if (key == "right") return letter('C');
        if (key == "left") return letter('D');
        if (key == "home") return letter('H');
        if (key == "end") return letter('F');
        if (key == "insert") return tilde(2);
        if (key == "delete") return tilde(3);
        if (key == "page-up") return tilde(5);
        if (key == "page-down") return tilde(6);
        if (key.size() > 1 && key[0] == 'f' && key[1] >= '1' && key[1] <= '9')
        {
            const int n = std::atoi(key.c_str() + 1);
            static const int codes[] = {15, 17, 18, 19, 20, 21, 23, 24};
            if (n >= 1 && n <= 4) return m > 1 ? esc + "[1;" + std::to_string(m) + (char)('P' + n - 1) : esc + "O" + (char)('P' + n - 1);
            return n >= 5 && n <= 12 ? tilde(codes[n - 5]) : "";
        }
        if (h.ctrl && key.size() == 1)
        {
            const char c = key[0];
            if ((c >= 'a' && c <= 'z') || (c >= '@' && c <= '_')) return alt + (char)(c & 0x1F);
            if (c == ' ' || c == '2') return alt + std::string(1, '\0');
            if (c == '/' || c == '-') return alt + "\x1f";
            if (c == '?') return alt + "\x7f";
        }
        return alt + key;
    }
}
}
