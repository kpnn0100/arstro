#!/bin/sh
# The drift test must FAIL when a committed document is edited, and the writer must repair it.
#   drift.sh <cmake> <svc dir> <synos-echo>
cmake=$1 svc=$2 bin=$3
dir=$(mktemp -d /dev/shm/synos-drift-XXXXXX 2>/dev/null || mktemp -d) || exit 1
trap 'rm -r "${dir:?}"' EXIT
run() { "$cmake" -DPROGRAM="$bin" -DDOCS="$dir" "$@" -P "$svc/cmake/ApiDoc.cmake" > /dev/null 2>&1; }
die() { echo "FAIL $1"; exit 1; }
cp "$svc/tests/echo/docs/API.md" "$svc/tests/echo/docs/api.json" "$dir/" || die "no committed document"
run || die "the committed document does not match"
for f in API.md api.json; do
  sed -i 's/Forget one text/Forget any text/' "$dir/$f"
  run && die "an edited $f was accepted"
  run -DWRITE=ON || die "the writer failed"
  run || die "the written document does not match"
  cmp -s "$dir/$f" "$svc/tests/echo/docs/$f" || die "the writer gave another $f"
  mv "$dir/$f" "$dir/away"
  run && die "a missing $f was accepted"
  mv "$dir/away" "$dir/$f"
done
# The example in the README is the file that is built.
awk '/^```cpp$/ && !n { n = 1; next } /^```$/ && n == 1 { n = 2 } n == 1' "$svc/README.md" > "$dir/example"
cmp "$dir/example" "$svc/tests/echo/main.cpp" || die "the README's example is not tests/echo/main.cpp"
echo "drift: all good"
