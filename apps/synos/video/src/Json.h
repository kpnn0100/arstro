/*
 *  synos-video — Json: just enough JSON for the .arh header, the take manifest and the job file.
 *  Whole numbers keep the text they were written with, so a 64-bit time stamp survives a round trip, and
 *  members keep their order. Unknown members written by another program are preserved (R-VIDEO-1).
 */
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace arstro
{
namespace video
{
    class Json
    {
    public:
        enum class Kind { Null, Bool, Number, String, Array, Object };

        Json() = default;
        Json(bool b) : mKind(Kind::Bool), mText(b ? "true" : "false") {}
        Json(int v) : Json((int64_t)v) {}
        Json(unsigned v) : Json((int64_t)v) {}
        Json(int64_t v) : mKind(Kind::Number), mText(std::to_string(v)) {}
        Json(uint64_t v) : mKind(Kind::Number), mText(std::to_string(v)) {}
        Json(double v);
        Json(const char *s) : mKind(Kind::String), mText(s) {}
        Json(std::string s) : mKind(Kind::String), mText(std::move(s)) {}
        static Json array() { Json j; j.mKind = Kind::Array; return j; }
        static Json object() { Json j; j.mKind = Kind::Object; return j; }

        Kind kind() const { return mKind; }
        bool isNull() const { return mKind == Kind::Null; }
        bool isObject() const { return mKind == Kind::Object; }
        /** "" / 0 / false when it is something else. */
        std::string text() const { return mKind == Kind::String ? mText : ""; }
        int64_t integer(int64_t otherwise = 0) const;
        double number(double otherwise = 0) const;
        bool flag() const { return mKind == Kind::Bool && mText == "true"; }

        /** A member of an object; Null when absent. */
        const Json &operator[](const std::string &key) const;
        Json &set(const std::string &key, Json v);
        void erase(const std::string &key);
        const std::vector<Json> &items() const { return mItems; }
        std::vector<Json> &items() { return mItems; }
        void push(Json v) { mItems.push_back(std::move(v)); }
        const std::vector<std::string> &keys() const { return mKeys; }

        /** Compact, or indented for a file a person may open. */
        std::string dump(bool pretty = false) const;
        static bool parse(const std::string &text, Json &out, std::string &error);

    private:
        void write(std::string &o, int indent) const;
        Kind mKind = Kind::Null;
        std::string mText;
        std::vector<std::string> mKeys;  // Object: keys, in step with mItems
        std::vector<Json> mItems;
    };

    /** Whole file; false when it cannot be read. */
    bool readFile(const std::string &path, std::string &out);
    /** Beside, flushed, renamed: never half a file. */
    bool writeFileAtomic(const std::string &path, const std::string &data, std::string &error);
}
}
