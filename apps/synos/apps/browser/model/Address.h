/* synos.browser — Address: what somebody typed, as a place to go (R-WEB-3, R-WEB-6). Pure. */
#pragma once
#include <string>

namespace arstro
{
namespace browser
{
    struct Address
    {
        std::string url;
        bool search = false;
        bool guessed = false;  // https was not typed, so http may be tried
    };
    /** An address, or else a search at `engine` (its address up to the words). Empty for nothing. */
    Address addressOf(const std::string &typed, const std::string &engine);
    /** http and https; nothing else is ever opened. */
    bool isWeb(const std::string &url);
    std::string hostOf(const std::string &url);   // without "www."
    /** As the bar shows it: no https://, no slash at the end. http:// stays, because it is worth seeing. */
    std::string shownAs(const std::string &url);
    std::string percent(const std::string &s);
}
}
