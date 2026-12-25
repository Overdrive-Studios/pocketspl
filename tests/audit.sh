#!/bin/bash
set -eu
mkdir -p build
cmp firmware/PocketSPL/ImageRoute.h firmware/PocketSPL-Sign/ImageRoute.h
cmp firmware/PocketSPL/UpdateTrial.h firmware/PocketSPL-Sign/UpdateTrial.h
for variant in STANDARD POCKETSPL_INTEGRATED; do
 c++ -std=c++17 -D"$variant" tests/routes.cpp -o "build/test-$variant"
 "build/test-$variant"
done
for test in regression scenarios wired pairing code-pairing remove-screen licence-revoke guards accuracy behaviour; do
 python3 "tests/$test.py"
done
python3 tests/release_guard.py
python3 tests/ps1s_publish.py
(cd ps1s && bash test.sh)
