"""Runs the meter's own checks for: requests from other websites, and what a factory reset keeps."""
import re, subprocess, tempfile, os
from pathlib import Path
m = Path("firmware/PocketSPL/PocketSPL.ino").read_text()
def fn(start):
    a = m.index(start); return m[a:m.index("\n}", a) + 2] + "\n"
code = r"""
#include <string>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <strings.h>
struct String : std::string { using std::string::string; String(const std::string& x) : std::string(x) {} String() {}
  int indexOf(const char* x, int f = 0) const { auto p = find(x, f); return p == npos ? -1 : (int)p; }
  int indexOf(char x, int f = 0) const { auto p = find(x, f); return p == npos ? -1 : (int)p; }
  String substring(int a, int b = -1) const { return b < 0 ? substr(a) : substr(a, b - a); }
  bool startsWith(const char* x) const { return rfind(x, 0) == 0; }
  bool endsWith(const char* x) const { size_t n = strlen(x); return size() >= n && !compare(size() - n, n, x); }
  bool equalsIgnoreCase(const String& o) const { return !strcasecmp(c_str(), o.c_str()); }
  void toLowerCase() { for (auto& c : *this) c = tolower(c); } };
bool factoryCalSet = true;
""" + fn("String urlHost(") + fn("bool localHost(") + fn("bool foreignPage(") + fn("bool keptByReset(") + r"""
int main() {
  auto ok = [](const char* s, const char* o, const char* r, const char* h) { return !foreignPage(s, o, r, h); };
  // the meter's own page, however it was opened
  assert(ok("", "", "http://192.168.4.1/", "192.168.4.1"));
  assert(ok("", "http://192.168.4.1", "http://192.168.4.1/", "192.168.4.1"));
  assert(ok("", "http://pocketspl-0007.local", "", "PocketSPL-0007.local"));
  assert(ok("", "", "http://pocketspl.local/?meter=1", "pocketspl.local"));
  assert(ok("", "", "", "pocketspl")); assert(ok("", "", "", "meter.lan:80")); assert(ok("same-origin", "", "", "10.0.0.9"));
  // signs and scripts send none of these headers
  assert(ok("", "", "", "192.168.1.40")); assert(ok("", "", "", ""));
  // another website, by each way a browser gives it away
  assert(!ok("cross-site", "", "", "192.168.1.40"));
  assert(!ok("", "http://evil.example", "", "192.168.1.40"));
  assert(!ok("", "null", "", "192.168.1.40"));
  assert(!ok("", "", "http://evil.example/page", "192.168.1.40"));
  assert(!ok("", "http://192.168.1.4", "", "192.168.1.40"));
  // a website whose own name was pointed at the meter: Origin and Host agree, but the name isn't local
  assert(!ok("", "http://evil.example", "http://evil.example/", "evil.example"));
  assert(!ok("", "", "", "192.168.1.40.evil.example")); assert(!ok("", "", "", "x.locall"));
  // factory reset
  for (const char* k : {"sn", "hwModel", "wired", "signMeter", "fcal", "fcalok", "cal", "lic_mtx", "lic_dlive", "rv_mtx", "lseq", "fwv", "fsSeen", "rstLog"}) assert(keptByReset(k));
  for (const char* k : {"pin", "apn", "app", "ns0", "np0", "np2", "alTopic", "mixPin", "venues", "sch", "limOn", "theme", "tcv", "removedSigns", "autoUpd", "latest"}) assert(!keptByReset(k));
  factoryCalSet = false; assert(!keptByReset("cal"));
  puts("Requests from other websites are refused, own pages and signs aren't; a factory reset keeps calibration, serial, model and licences only: passed");
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = os.path.join(d, "g")
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fsanitize=undefined,address", "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)
# every state-changing address uses the check, and the headers it needs are collected
assert '"Origin", "Referer", "If-None-Match" }; server.collectHeaders(hdrs, 5);' in m
for name in ("handleSet", "handleJoin", "handleNet", "handleTime", "handleScan", "handleLogName", "handleLogoDel", "removeSign", "submitSignCode", "handleSignKey"):
    assert "rejectCrossSite()" in fn("void %s() {" % name), name
for src in (m, Path("firmware/PocketSPL-Sign/PocketSPL-Sign.ino").read_text()):
    assert '#include "UpdateTrial.h"' in src and "updateTrialTick(" in src and "updateTrialStart(" in src
assert "bool verifyRollbackLater() { return true; }" in Path("firmware/PocketSPL/UpdateTrial.h").read_text()
print("Every address that changes something is covered; updates start on trial")
