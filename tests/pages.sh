#!/bin/bash
# Browser tests of the phone pages, run against the BUILT firmware files.
#   bash tests/pages.sh <standard meter .bin> [<integrated meter .bin>]
# Needs Chrome and playwright-core (CI: npm i playwright-core@1.66.0).
set -eu
std="$1"; int="${2:-}"
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
page() {   # the meter's main phone page, read out of a .bin (the biggest embedded HTML document)
  python3 - "$1" "$2" <<'PY'
import re,sys
b=open(sys.argv[1],'rb').read()
docs=[b[m.start():b.find(b'</html>',m.start())+7] for m in re.finditer(rb'<!DOCTYPE html>',b,re.I)]
assert docs, 'no page found'
open(sys.argv[2],'wb').write(max(docs,key=len))
PY
}
for t in mobile code-ui sign-update phone-truth; do echo "== $t (standard)"; node "tests/$t.cjs" "$std"; done
if [ -n "$int" ]; then
  page "$int" "$d/int.html"
  for t in mobile code-ui sign-update phone-truth; do echo "== $t (PS-1S)"; node "tests/$t.cjs" "$int"; done
  for t in display-wifi guided-setup; do echo "== $t (PS-1S only)"; node "tests/$t.cjs" "$d/int.html"; done
fi
