#!/bin/bash
set -e
d=$(mktemp -d)
trap 'rm -f "$d/test" "$d/service.h" "$d/test.cpp"; rmdir "$d"' EXIT
sed '/^#include/d' service.h > "$d/service.h"
cp test.cpp "$d/"
for mode in PS_METER PS_DISPLAY; do
 if [ "$(uname)" = Darwin ]; then libs=(-lz); else libs=(-lz -lcrypto); fi
 "${CXX:-c++}" -std=c++17 -Wno-deprecated-declarations -D$mode "$d/test.cpp" "${libs[@]}" -o "$d/test"
 "$d/test"
done
