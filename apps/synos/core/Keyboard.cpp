#include "Keyboard.h"
#include <algorithm>
#include <cmath>
#include <sstream>

namespace arstro
{
namespace shell
{
    // ── the layouts ──────────────────────────────────────────────────────────────────────────

    const std::vector<KeyLayout> &keyLayouts()
    {
        static const std::vector<KeyLayout> all = {
            {"en", "English", "EN", {"qwertyuiop", "asdfghjkl", "^zxcvbnm<"},
             {{"a", {"a à á â ä ã å æ"}}, {"c", {"c ç"}}, {"e", {"e è é ê ë"}}, {"i", {"i ì í î ï"}}, {"n", {"n ñ"}},
              {"o", {"o ò ó ô ö õ ø"}}, {"u", {"u ù ú û ü"}}, {"y", {"y ý ÿ"}}}},
            // A row is a letter's shape, a column its tone: level, huyền, sắc, hỏi, ngã, nặng.
            {"vi", "Tiếng Việt", "VI", {"qwertyuiop", "asdfghjkl", "^zxcvbnm<"},
             {{"a", {"a à á ả ã ạ", "ă ằ ắ ẳ ẵ ặ", "â ầ ấ ẩ ẫ ậ"}},
              {"e", {"e è é ẻ ẽ ẹ", "ê ề ế ể ễ ệ"}},
              {"i", {"i ì í ỉ ĩ ị"}},
              {"o", {"o ò ó ỏ õ ọ", "ô ồ ố ổ ỗ ộ", "ơ ờ ớ ở ỡ ợ"}},
              {"u", {"u ù ú ủ ũ ụ", "ư ừ ứ ử ữ ự"}},
              {"y", {"y ỳ ý ỷ ỹ ỵ"}},
              {"d", {"d đ"}}}},
        };
        return all;
    }

    const KeyLayout *keyLayout(const std::string &id)
    {
        for (const KeyLayout &l : keyLayouts())
            if (id == l.id) return &l;
        return nullptr;
    }

    /** The layers every layout shares. ^ here is the key to the other layer of symbols. */
    static const char *const kSymbols[3] = {"1234567890", "@#$_&-+()/", "^*\"':;!?<"};
    static const char *const kMore[3] = {"~`|^=[]{}\\", "€£₫¥°•%<>", "^«»…×÷§¿<"};
    static const char *const kNumber[3] = {"123<", "456-", "789."};
    static const char *const kCom = ".com";
    static const std::vector<KeyOthers> kOthers = {
        {".", {". ? ! / - _ @"}}, {",", {", ; : ' \""}}, {"-", {"- _ – —"}}, {kCom, {".com .vn .net .org"}}, {"$", {"$ € £ ₫ ¥"}}, {"\"", {"\" “ ” „"}}, {"'", {"' ‘ ’"}}};

    const char *roleName(KeyRole r)
    {
        switch (r)
        {
        case KeyRole::Space: return "space";
        case KeyRole::Shift: return "shift";
        case KeyRole::Backspace: return "backspace";
        case KeyRole::Enter: return "enter";
        case KeyRole::Letters: return "letters";
        case KeyRole::Symbols: return "symbols";
        case KeyRole::More: return "more";
        case KeyRole::Layout: return "layout";
        case KeyRole::Hide: return "hide";
        default: return "";
        }
    }

    double keyb::repeatPause(int n) { return std::max(kRepeatLastMs, kRepeatFirstMs * std::pow(kRepeatFaster, n)); }

    std::string keyb::upper(const std::string &letter)
    {
        std::string out;
        for (size_t i = 0, n = 0; i < letter.size(); i += n ? n : 1)
        {
            uint32_t c = text::decode(letter, i, n);
            if (c >= 'a' && c <= 'z') c -= 32;
            else if (c >= 0xE0 && c <= 0xFE && c != 0xF7) c -= 32;            // à … þ
            else if (c == 0xFF) c = 0x178;                                    // ÿ
            else if ((c >= 0x100 && c < 0x130) || (c >= 0x168 && c < 0x178)   // ă đ ĩ, ũ
                     || c == 0x1A1 || (c >= 0x1EA0 && c < 0x1F00)) c &= ~1u;  // ơ, the tones
            else if (c == 0x1B0) c = 0x1AF;                                   // ư
            text::encode(c, out);
        }
        return out;
    }

    // ── where the keys are ───────────────────────────────────────────────────────────────────

    static std::vector<std::string> letters(const char *row)
    {
        std::vector<std::string> out;
        const std::string s = row;
        for (size_t i = 0; i < s.size();)
        {
            const size_t e = text::stepAfter(s, i);
            out.push_back(s.substr(i, e - i));
            i = e;
        }
        return out;
    }

    static std::vector<std::string> words(const char *row)
    {
        std::vector<std::string> out;
        std::istringstream in(row ? row : "");
        for (std::string w; in >> w;) out.push_back(w);
        return out;
    }

    namespace
    {
        struct Cell { Key key; double grow, most; };

        /** One row as the page's flex box lays it out: each key grows by its share up to its limit,
         *  what the limited ones leave goes to the others, and the row stands in the middle. */
        void placeRow(const std::vector<Cell> &row, double w, double y, double h, std::vector<Key> &out)
        {
            std::vector<double> width(row.size(), -1.0);
            double left = w - 2 * keyb::kPadX - keyb::kGap * (double)(row.size() - 1);
            for (bool again = true; again;)
            {
                again = false;
                double grow = 0;
                for (size_t i = 0; i < row.size(); ++i)
                    if (width[i] < 0) grow += row[i].grow;
                const double share = grow > 0 ? left / grow : 0;
                for (size_t i = 0; i < row.size(); ++i)
                    if (width[i] < 0 && row[i].grow * share > row[i].most)
                    {
                        width[i] = row[i].most;
                        left -= width[i];
                        again = true;
                    }
                if (again) continue;
                for (size_t i = 0; i < row.size(); ++i)
                    if (width[i] < 0) { width[i] = row[i].grow * share; left -= width[i]; }
            }
            double x = keyb::kPadX + std::max(0.0, left) * 0.5;
            for (size_t i = 0; i < row.size(); ++i)
            {
                Key k = row[i].key;
                k.x = x;
                k.y = y;
                k.w = width[i];
                k.h = h;
                out.push_back(k);
                x += width[i] + keyb::kGap;
            }
        }

        Cell cell(KeyRole r, const std::string &s, double grow, double most)
        {
            Cell c;
            c.key.role = r;
            c.key.text = s;
            c.grow = grow;
            c.most = most;
            return c;
        }
        /** A key of one width: every one is, but the space bar and the ends of a row. */
        Cell sized(KeyRole r, const std::string &s, double w) { return cell(r, s, w, w); }
    }

    void Keyboard::rebuild()
    {
        static const char *const kEnter[] = {"Done", "Next", "Search", "Go"};
        const KeyLayer layer = mModel.layer;
        const double kh = mH <= keyb::kShort ? keyb::kKeyHShort : keyb::kKeyH;
        const char *const *rows = layer == KeyLayer::Letters ? mLayout->rows : layer == KeyLayer::Symbols ? kSymbols : layer == KeyLayer::More ? kMore : kNumber;
        const bool number = layer == KeyLayer::Number;
        // On the number pad every key is as wide as the others, so its columns are straight.
        const double pad = std::min(keyb::kWideMax, (mW - 2 * keyb::kPadX - 3 * keyb::kGap) / 4.0);
        // Everywhere else a key is a tenth of the sheet: a row of nine stands half a key in, and a key at the end of a row
        // (`end`) takes what seven letters leave, so the rows line up as on any keyboard.
        const double unit = std::min(keyb::kKeyMax, (mW - 2 * keyb::kPadX - 9 * keyb::kGap) / 10.0);
        const double end = 1.5 * unit + 0.5 * keyb::kGap;
        mModel.height = keyb::height(mH);
        mModel.keys.clear();
        double y = keyb::kPadTop;
        for (int r = 0; r < 3; ++r, y += kh + keyb::kGap)
        {
            std::vector<Cell> row;
            const std::vector<std::string> keys = letters(rows[r]);
            for (size_t i = 0; i < keys.size(); ++i)
            {
                Cell c = sized(KeyRole::Char, keys[i], number ? pad : unit);
                // The marks are marks only at the ends of a row: < is also a character to type.
                if (keys[i] == "<" && i + 1 == keys.size()) c = sized(KeyRole::Backspace, "Delete", number ? pad : end);
                else if (keys[i] == "^" && i == 0)
                    c = layer == KeyLayer::Letters ? sized(KeyRole::Shift, "Shift", end)
                        : layer == KeyLayer::Symbols ? sized(KeyRole::More, "#+=", end) : sized(KeyRole::Symbols, "123", end);
                row.push_back(c);
            }
            placeRow(row, mW, y, kh, mModel.keys);
        }
        if (number)
        {
            const double two = 2 * pad + keyb::kGap;
            placeRow({cell(KeyRole::Hide, "", pad, pad), cell(KeyRole::Char, "0", two, two), cell(KeyRole::Enter, kEnter[(int)mEnter], pad, pad)},
                     mW, y, kh, mModel.keys);
            return;
        }
        const bool email = mKind == text::Kind::Email, url = mKind == text::Kind::Url;
        const auto key = [&](const char *c) { return sized(KeyRole::Char, c, unit); };
        const double space = 3 * unit + 2 * keyb::kGap;  // the letters c to b stand over it
        std::vector<Cell> row = {layer == KeyLayer::Letters ? sized(KeyRole::Symbols, "123", end) : sized(KeyRole::Letters, "abc", end),
                                 sized(KeyRole::Layout, mLayout->tag, unit), key(email ? "@" : url ? "/" : ",")};
        // A mail address holds no space. A web address shares its place: what is typed there may be a search.
        if (email) row.push_back(sized(KeyRole::Char, kCom, space));
        else row.push_back(sized(KeyRole::Space, "space", url ? end : space));
        if (url) row.push_back(sized(KeyRole::Char, kCom, end));
        row.push_back(key("."));
        row.push_back(sized(KeyRole::Hide, "", unit));
        row.push_back(sized(KeyRole::Enter, kEnter[(int)mEnter], end));
        placeRow(row, mW, y, kh, mModel.keys);
    }

    int Keyboard::keyAt(double x, double y) const
    {
        // The nearest key: a gap belongs to its neighbours, and a miss at the edge to the last key.
        // The row counts first, so a finger between two rows never reaches a far key.
        const double top = mH - mModel.height;
        if (y < top - keyb::kKeyH) return -1;  // drawn well off the keyboard: a change of mind
        int best = -1;
        double least = 1e18;
        for (size_t i = 0; i < mModel.keys.size(); ++i)
        {
            const Key &k = mModel.keys[i];
            const double dx = std::max({k.x - x, 0.0, x - k.x - k.w}), dy = std::max({top + k.y - y, 0.0, y - top - k.y - k.h});
            const double d = dy * 1000.0 + dx;
            if (d < least) { least = d; best = (int)i; }
        }
        return best;
    }

    // ── state ────────────────────────────────────────────────────────────────────────────────

    void Keyboard::setScreen(double w, double h)
    {
        mW = w;
        mH = h;
        cancel();
        rebuild();
    }

    void Keyboard::setLayout(const std::string &id)
    {
        if (const KeyLayout *l = keyLayout(id)) mLayout = l;
        cancel();
        rebuild();
    }

    void Keyboard::setLayer(KeyLayer l)
    {
        mModel.layer = l;
        cancel();
        rebuild();
    }

    void Keyboard::setField(text::Kind kind, text::Enter enter)
    {
        mKind = kind;
        mEnter = enter;
        mModel.shift = KeyShift::Off;
        setLayer(kind == text::Kind::Number ? KeyLayer::Number : KeyLayer::Letters);
    }

    void Keyboard::show()
    {
        if (mModel.up()) return;
        mModel.phase = KeyboardPhase::Rising;
        mPhaseAt = -1;
    }

    void Keyboard::hide()
    {
        if (!mModel.up()) return;
        cancel();
        mModel.phase = KeyboardPhase::Leaving;
        mPhaseAt = -1;
    }

    std::string KeyboardModel::label(const Key &k) const
    {
        return k.role == KeyRole::Char && layer == KeyLayer::Letters && shift != KeyShift::Off && k.text != kCom ? keyb::upper(k.text) : k.text;
    }

    const KeyOthers *Keyboard::others(const Key &k) const
    {
        if (k.role != KeyRole::Char || mModel.layer == KeyLayer::Number) return nullptr;
        if (mModel.layer == KeyLayer::Letters)
            for (const KeyOthers &o : mLayout->others)
                if (k.text == o.key) return &o;
        for (const KeyOthers &o : kOthers)
            if (k.text == o.key) return &o;
        return nullptr;
    }

    // ── a finger ─────────────────────────────────────────────────────────────────────────────

    void Keyboard::type(const std::string &s, std::vector<KeyAct> &acts)
    {
        acts.push_back({KeyRole::Char, s});
        if (mModel.shift == KeyShift::Once) mModel.shift = KeyShift::Off;
    }

    void Keyboard::act(const Key &given, double tMs, std::vector<KeyAct> &acts)
    {
        const Key k = given;  // a change of layer replaces the keys
        switch (k.role)
        {
        case KeyRole::Char: type(mModel.label(k), acts); return;
        case KeyRole::Space: acts.push_back({KeyRole::Space, " "}); return;
        case KeyRole::Shift:
            if (mModel.shift == KeyShift::Off) { mModel.shift = KeyShift::Once; mShiftAt = tMs; }
            else mModel.shift = mModel.shift == KeyShift::Once && tMs - mShiftAt <= keyb::kDoubleTapMs ? KeyShift::Locked : KeyShift::Off;
            return;
        case KeyRole::Letters: setLayer(KeyLayer::Letters); return;
        case KeyRole::Symbols: setLayer(KeyLayer::Symbols); return;
        case KeyRole::More: setLayer(KeyLayer::More); return;
        default: acts.push_back({k.role, ""}); return;
        }
    }

    void Keyboard::down(double x, double y, double tMs, std::vector<KeyAct> &acts)
    {
        cancel();
        const int i = keyAt(x, y);
        if (i < 0) return;
        mModel.pressed = i;
        ++mModel.presses;
        mPressAt = tMs;
        mX = x;
        mY = y;
        if (mModel.keys[(size_t)i].role != KeyRole::Backspace) return;
        acts.push_back({KeyRole::Backspace, ""});
        mRepeats = 0;
        mNextRepeat = tMs + keyb::kRepeatDelayMs;
    }

    void Keyboard::move(double x, double y, double tMs)
    {
        mX = x;
        mY = y;
        KeyPopup &p = mModel.popup;
        if (p.open)
        {
            // From where the finger was when they opened: the first letter is over it, wherever on
            // the key it landed.
            const double dx = (p.mirrored ? mOpenX - x : x - mOpenX) / keyb::kCell, dy = (mOpenY - y) / keyb::kCell;
            p.row = std::clamp((int)std::lround(dy), 0, (int)p.rows.size() - 1);
            p.col = std::clamp((int)std::lround(dx), 0, (int)p.rows[(size_t)p.row].size() - 1);
            return;
        }
        if (!pressed() || mModel.keys[(size_t)mModel.pressed].role != KeyRole::Char) return;
        const int i = keyAt(x, y);
        if (i < 0 || i == mModel.pressed || mModel.keys[(size_t)i].role != KeyRole::Char) return;
        mModel.pressed = i;
        ++mModel.presses;
        mPressAt = tMs;
    }

    void Keyboard::up(double x, double y, double tMs, std::vector<KeyAct> &acts)
    {
        if (!pressed()) return;
        move(x, y, tMs);
        const Key k = mModel.keys[(size_t)mModel.pressed];
        const int at = keyAt(x, y);
        const bool on = mModel.popup.open || (k.role == KeyRole::Char ? at >= 0 : at == mModel.pressed);  // sliding off a function key is a no
        const KeyPopup p = mModel.popup;
        cancel();
        if (p.open) type(p.rows[(size_t)p.row][(size_t)p.col], acts);
        else if (on && k.role != KeyRole::Backspace) act(k, tMs, acts);
    }

    void Keyboard::cancel()
    {
        mModel.pressed = -1;
        mModel.popup = KeyPopup{};
    }

    void Keyboard::openPopup()
    {
        const Key &k = mModel.keys[(size_t)mModel.pressed];
        const KeyOthers *o = others(k);
        if (!o) return;
        const bool capital = mModel.label(k) != k.text;
        KeyPopup p;
        size_t most = 0;
        for (const char *r : o->rows)
        {
            std::vector<std::string> row = words(r);
            if (row.empty()) continue;
            for (std::string &s : row)
                if (capital) s = keyb::upper(s);
            most = std::max(most, row.size());
            p.rows.push_back(row);
        }
        p.open = true;
        p.w = (double)most * keyb::kCell + 2 * keyb::kCellPad;
        p.h = (double)p.rows.size() * keyb::kCell + 2 * keyb::kCellPad;
        const double middle = k.x + k.w * 0.5, half = keyb::kCell * 0.5 + keyb::kCellPad;
        p.mirrored = middle - half + p.w > mW - 4.0;
        p.x = std::clamp(p.mirrored ? middle + half - p.w : middle - half, 4.0, std::max(4.0, mW - 4.0 - p.w));
        p.y = std::max(4.0, mH - mModel.height + k.y - keyb::kGap - p.h);
        mOpenX = mX;
        mOpenY = mY;
        mModel.popup = p;
    }

    bool Keyboard::tick(double tMs, std::vector<KeyAct> &acts)
    {
        bool changed = false;
        if (mModel.phase == KeyboardPhase::Rising || mModel.phase == KeyboardPhase::Leaving)
        {
            const bool rising = mModel.phase == KeyboardPhase::Rising;
            if (mPhaseAt < 0) mPhaseAt = tMs;
            else if (tMs - mPhaseAt >= (rising ? keyb::kRiseMs : keyb::kLeaveMs))
            {
                mModel.phase = rising ? KeyboardPhase::Shown : KeyboardPhase::Hidden;
                changed = true;
            }
        }
        if (!pressed()) return changed;
        const KeyRole role = mModel.keys[(size_t)mModel.pressed].role;
        if (role == KeyRole::Backspace)
            while (tMs >= mNextRepeat)
            {
                acts.push_back({KeyRole::Backspace, ""});
                // A shell that stood still for a second must not then eat a whole line at once.
                if (tMs - mNextRepeat > 250.0) mNextRepeat = tMs;
                mNextRepeat += keyb::repeatPause(mRepeats++);
            }
        else if (!mModel.popup.open && tMs - mPressAt >= keyb::kHoldMs)
        {
            openPopup();
            changed = changed || mModel.popup.open;
        }
        return changed || !acts.empty();
    }

    bool Keyboard::press(const std::string &name, double tMs, std::vector<KeyAct> &acts)
    {
        for (const Key &k : mModel.keys)
            if (name == (k.role == KeyRole::Char ? k.text : roleName(k.role))) { act(k, tMs, acts); return true; }
        // A capital, or one of a key's other letters: typed as it is named.
        const bool cased = mModel.layer == KeyLayer::Letters;
        for (const Key &k : mModel.keys)
        {
            if (k.role != KeyRole::Char) continue;
            bool found = cased && name == keyb::upper(k.text);
            if (const KeyOthers *o = others(k))
                for (const char *r : o->rows)
                    for (const std::string &s : words(r)) found = found || name == s || (cased && name == keyb::upper(s));
            if (found) { type(name, acts); return true; }
        }
        return false;
    }
}
}
