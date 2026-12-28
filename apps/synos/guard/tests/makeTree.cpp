/* makeTree board|desktop|empty <dir>: a fake machine for the shell tests. */
#include "Tree.h"

int main(int argc, char **argv)
{
    if (argc != 3) return 2;
    const Tree t(argv[2]);
    std::filesystem::create_directories(t.root);
    const std::string kind = argv[1];
    if (kind == "board") t.board();
    else if (kind == "desktop") t.desktop();
    else if (kind != "empty") return 2;
}
