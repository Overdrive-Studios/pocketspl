#!/bin/bash
# Browser tests of the phone pages, run against the BUILT firmware files (the pages are read out of the .bin).
#   bash tests/pages.sh <standard meter .bin> [<integrated meter .bin>]
# Needs Chrome and playwright-core (CI: npm i playwright-core@1.66.0).
set -eu
std="$1"; int="${2:-}"
for t in mobile code-ui sign-update display-wifi guided-setup; do echo "== $t (standard)"; node "tests/$t.cjs" "$std"; done
if [ -n "$int" ]; then
  for t in mobile code-ui sign-update; do echo "== $t (PS-1S)"; node "tests/$t.cjs" "$int"; done
fi
