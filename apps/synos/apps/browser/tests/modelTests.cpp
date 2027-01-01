/* synos.browser — what needs no engine: addresses, places, a picture. */
#include "model/Address.h"
#include "model/Places.h"
#include "model/Pipe.h"
#include <cstdio>
#include <filesystem>
#include <sys/stat.h>

using namespace arstro::browser;
static int gChecks = 0, gFailed = 0;
#define CHECK(x) do { ++gChecks; if (!(x)) { ++gFailed; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); } } while (0)

int main(int argc, char **argv)
{
    const std::string find = "https://find.test/?q=";
    const auto to = [&](const char *s) { return addressOf(s, find).url; };
    CHECK(to("example.com") == "https://example.com" && addressOf("example.com", find).guessed);
    CHECK(to("  https://a.b/c?d=e#f ") == "https://a.b/c?d=e#f" && !addressOf("http://a.b", find).guessed);
    CHECK(to("a.vn/x y") == find + "a.vn%2Fx%20y");  // words
    CHECK(to("localhost:8080/x") == "http://localhost:8080/x" && to("192.168.1.20") == "http://192.168.1.20" && to("pi.local") == "http://pi.local");
    CHECK(to("thời tiết") == find + "th%E1%BB%9Di%20ti%E1%BA%BFt");
    CHECK(to("weather") == find + "weather" && to("3.14") == find + "3.14" && to("what?") == find + "what%3F" && to("") == "" && to("   ") == "");
    // Nothing but the web is opened: these are words.
    for (const char *s : {"javascript:alert(1)", "file:///etc/passwd", "chrome://settings", "data:text/html,x", "about:blank", "view-source:a.b"})
        CHECK(addressOf(s, find).search && !isWeb(s));
    CHECK(isWeb("HTTPS://X") && !isWeb("httpx://x") && to("https://") == find + "https%3A%2F%2F");
    CHECK(hostOf("https://www.a.b:81/x") == "a.b" && hostOf("https://bank.com@evil.test/") == "evil.test");
    CHECK(shownAs("https://a.b/") == "a.b" && shownAs("http://a.b/") == "http://a.b" && shownAs("https://a.b/c/") == "a.b/c/" && shownAs("about:blank") == "");

    const std::string dir = argc > 1 ? argv[1] : "places-test";
    std::filesystem::remove_all(dir);
    {
        Places p(dir);
        p.seen("https://a.test/", "First\tone", 10);
        p.seen("https://b.test/", "Second", 20);
        p.seen("https://a.test/", "", 30);
        p.seen("about:blank", "", 40);
        p.setFavourite("https://c.test/", "Third", true);
        p.saveTabs({"https://a.test/", "https://b.test/"}, 1);
    }
    Places p(dir);
    CHECK(p.find("", 9).size() == 3 && p.find("", 9)[0].url == "https://a.test/" && p.find("", 9)[0].title == "First one" && p.find("", 9)[0].times == 2);
    CHECK(p.find("SECOND b.te", 9).size() == 1 && p.find("nothing", 9).empty() && p.find("test", 1).size() == 1);
    size_t open = 9;
    CHECK(p.tabs(open).size() == 2 && open == 1);
    struct stat s{};
    for (const char *f : {"/places", "/tabs"}) CHECK(stat((dir + f).c_str(), &s) == 0 && (s.st_mode & 077) == 0);
    for (int i = 0; i < 450; ++i) p.seen("https://x.test/" + std::to_string(i), "", 100 + i);
    CHECK(p.find("", 1000).size() <= Places::kMost && p.favourite("https://c.test/"));
    p.clearSeen();
    CHECK(p.find("", 9).size() == 1 && p.favourites().size() == 1);

    Picture none;
    CHECK(!decodePicture("!!!!", 4, none) && !decodePicture("AAAA", 4, none) && !decodePicture("", 0, none));
    Pipe nobody;
    CHECK(!nobody.running() && nobody.take().empty());
    nobody.start("/nonexistent", {});
    nobody.send("{}");
    nobody.stop(200);
    CHECK(!nobody.running());
    std::printf("%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
