/*
 *  KeyField — synos' keyboard for an app with text fields of its own (R-SYNOS-3). To synos it is the field with the
 *  focus; what is typed goes on as the key events a desktop window would get. Nothing of it is drawn or can be touched.
 */
#pragma once
#include "TextField.h"

namespace arstro
{
namespace solaris_synos
{
    class KeyField : public kit::TextField
    {
    public:
        std::function<void(const artboard::KeyEvent &)> onKey;

        KeyField() { opacity.set(0.0); }

        void type(const std::string &utf8) override
        {
            artboard::KeyEvent e;
            e.type = artboard::KeyEvent::Type::Text;
            e.text = utf8;
            if (onKey) onKey(e);
        }
        void key(const std::string &name) override
        {
            artboard::KeyEvent e;
            e.type = artboard::KeyEvent::Type::Down;
            e.shift = name.compare(0, 6, "shift-") == 0;
            const std::string k = e.shift ? name.substr(6) : name;
            static const std::pair<const char *, int> plain[] = {{"backspace", 8}, {"tab", 9}, {"enter", 13}, {"escape", 27}, {"end", 35}, {"home", 36},
                                                                 {"left", 37}, {"up", 38}, {"right", 39}, {"down", 40}, {"delete", 46}};
            static const std::pair<const char *, int> held[] = {{"select-all", 'A'}, {"copy", 'C'}, {"cut", 'X'}, {"paste", 'V'}};
            for (const auto &p : plain) if (k == p.first) e.keyCode = p.second;
            for (const auto &p : held) if (k == p.first) { e.keyCode = p.second; e.ctrl = true; }
            if (e.keyCode && onKey) onKey(e);
        }

    protected:
        bool hitTestSelf(const artboard::Point &) const override { return false; }
        bool handleGesture(const artboard::Gesture &, const artboard::Point &) override { return false; }
    };
}
}
