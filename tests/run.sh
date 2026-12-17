#!/bin/sh
# Run from any directory with a C++11 compiler and the zlib development files.
set -eu
tmp=$(mktemp -d)
trap 'rm -f "$tmp/replay" "$tmp"/*.o; rmdir "$tmp"' EXIT
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
if [ -n "${ZLIB_SRC:-}" ]; then
    for f in adler32 deflate inflate inffast inftrees trees zutil; do
        "${CC:-cc}" -Os -DZ_PREFIX -DNO_GZIP -c "$ZLIB_SRC/$f.c" -o "$tmp/$f.o"
    done
    "${CXX:-c++}" -std=c++11 -Wall -Wextra -DZ_PREFIX -DNO_GZIP -I"$ZLIB_SRC" \
        -I"$root/wic64" "$root/tests/httpBody.cpp" "$root/wic64/httpBody.cpp" "$tmp"/*.o -o "$tmp/replay"
else
    "${CXX:-c++}" -std=c++11 -Wall -Wextra -I"$root/wic64" \
        "$root/tests/httpBody.cpp" "$root/wic64/httpBody.cpp" -lz -o "$tmp/replay"
fi
"$tmp/replay" "$@"
