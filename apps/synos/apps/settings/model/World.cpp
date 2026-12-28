#include "World.h"
#include "ntwb/Json.h"

namespace arstro
{
namespace settings
{
    bool Api::read(const std::string &json)
    {
        std::string error;
        const ntwb::Json doc = ntwb::Json::parse(json, error);
        if (!doc["settings"].isArray()) return false;
        settings.clear();
        for (const ntwb::Json &j : doc["settings"].items())
        {
            Setting s;
            s.type = j["type"].asString();
            s.unit = j["unit"].asString();
            for (const ntwb::Json &v : j["values"].items()) s.values.push_back(v.asString());
            s.ranged = j["min"].isNumber() && j["max"].isNumber();
            s.min = j["min"].asNumber();
            s.max = j["max"].asNumber();
            settings[j["key"].asString()] = s;
        }
        return true;
    }

    const Setting *Api::find(const std::string &key) const
    {
        const auto i = settings.find(key);
        return i == settings.end() ? nullptr : &i->second;
    }

    std::string Service::trouble() const
    {
        if (!running || !state.has("available") || state.flag("available")) return "";
        const std::string why = state.text("reason");
        return why.empty() ? "It did not say why." : why;
    }

    bool World::installed(const std::string &id) const
    {
        for (const InstalledApp &a : apps)
            if (a.id == id) return true;
        return false;
    }

    void World::readShell(const std::vector<std::string> &stateLines)
    {
        apps.clear();
        for (const std::string &l : stateLines)
        {
            if (l.compare(0, 6, "agent=") == 0) agents = std::atoi(l.c_str() + 6);
            if (l.compare(0, 4, "app ") != 0) continue;
            // `app <id> name=... version=... [system]`: the id has no key, so it is taken off first.
            const size_t space = l.find(' ', 4);
            if (space == std::string::npos) continue;
            InstalledApp a;
            a.id = l.substr(4, space - 4);
            std::string rest = l.substr(space);
            const std::string mark = " system";
            if (rest.size() >= mark.size() && rest.compare(rest.size() - mark.size(), mark.size(), mark) == 0)
            {
                a.system = true;
                rest.resize(rest.size() - mark.size());
            }
            svc::Record r;
            if (!svc::parseRecord("app" + rest, r)) continue;
            a.name = r.text("name");
            a.version = r.text("version");
            apps.push_back(a);
        }
    }
}
}
