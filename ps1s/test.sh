#!/bin/bash
set -e
d=$(mktemp -d)
trap 'rm -f "$d/test" "$d/service.h" "$d/test.cpp"; rmdir "$d"' EXIT
sed '/^#include/d' service.h > "$d/service.h"
cp test.cpp "$d/"
for mode in PS_METER PS_DISPLAY; do
 clang++ -std=c++17 -Wno-deprecated-declarations -D$mode "$d/test.cpp" -lz -o "$d/test"
 "$d/test"
done
