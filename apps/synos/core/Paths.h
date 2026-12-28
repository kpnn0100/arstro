/*
 *  synos-shell — where things are on this machine (R-SYNOS-12, R-SYNOS-13).
 *
 *  Host-side code, like AppRegistry: it reads the environment and the disk, and the service never
 *  includes it. An empty string always means "there is no such place here".
 */
#pragma once
#include <string>

namespace arstro
{
namespace shell
{
    /** The directory the running program is in, links resolved. */
    std::string programDir();
    /** `<prefix>/lib/synos/apps`, for a program installed in `<prefix>/bin`. */
    std::string installedAppRoot();
    /** `$XDG_DATA_HOME/synos/apps`, else `~/.local/share/synos/apps`: the user's own apps. */
    std::string userAppRoot();
    /** `$XDG_CONFIG_HOME/synos/shell.conf`, else `~/.config/synos/shell.conf`. */
    std::string configFile();
    /** `$SYNOS_RUNTIME_DIR`, else `$XDG_RUNTIME_DIR/synos`, else `/tmp/synos-<uid>`. Made if it is
     *  missing, private to the user; empty if it cannot be made or belongs to somebody else. */
    std::string runtimeDir();
}
}
