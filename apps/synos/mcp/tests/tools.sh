#!/bin/sh
# tools.sh <synos-cc> <docs> [--write]: the committed tool catalogue is what the program prints (R-MCP-11).
set -eu
CC=$1; DOCS=$2
if [ "${3:-}" = --write ]; then
  "$CC" mcp --tools > "$DOCS/TOOLS.md"; "$CC" mcp --tools --json > "$DOCS/tools.json"; exit 0
fi
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
"$CC" mcp --tools > "$T/TOOLS.md"; "$CC" mcp --tools --json > "$T/tools.json"
rc=0
for f in TOOLS.md tools.json; do
  diff -u "$DOCS/$f" "$T/$f" || { echo "FAIL: $f is not what synos-cc prints — build synos-cc-tools-doc and commit it"; rc=1; }
done
exit $rc
