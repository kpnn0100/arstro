/*
 *  synos_svc — Paths: where a service's socket and settings live (R-SVC-10, R-SVC-18).
 *  An environment variable that is set but empty counts as not set.
 */
#pragma once
#include <string>

namespace arstro
{
namespace svc
{
    /** `$SYNOS_RUNTIME_DIR`, else `$XDG_RUNTIME_DIR/synos`, else `/tmp/synos-<uid>`. */
    std::string runtimeDir();
    /** `<runtimeDir>/<name>.sock` */
    std::string socketPath(const std::string &name);
    /** `$XDG_CONFIG_HOME/synos/<name>.conf`, else `~/.config/synos/<name>.conf`. */
    std::string settingsPath(const std::string &name);
    /** The same file under a private root: `<root>/config/synos/<name>.conf`. */
    std::string settingsPath(const std::string &name, const std::string &root);

    /** Make a directory and its parents, new ones with mode 0700. */
    bool makeDirs(const std::string &dir, std::string &error);
    /** The /tmp fallback is a shared place: refuse one that is not ours alone. True for the other
     *  two, and when the directory does not exist yet. */
    bool trustRuntimeDir(std::string &error);
}
}
