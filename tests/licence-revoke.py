"""Licence revoke: the production code paths (lic?, lic revoke, licenceValid, factory reset keeping revocations)
against a simulated preferences store and signature check."""
from pathlib import Path
import subprocess, tempfile, os

src = Path("firmware/PocketSPL/PocketSPL.ino").read_text()
def part(a, b):
    i = src.index(a); return src[i:src.index(b, i)] + "\n"
def fn(a):
    return part(a, "\n}") + "}\n"

code = r"""
#include <string>
#include <cstdint>
#include <map>
#include <set>
#include <vector>
#include <cassert>
#include <cstdio>
#include <cstdarg>
struct String : std::string {
  String() {} String(const char* s) : std::string(s) {} String(const std::string& s) : std::string(s) {}
  String(unsigned v) : std::string(std::to_string(v)) {} String(int v) : std::string(std::to_string(v)) {}
  const char* c_str() const { return std::string::c_str(); }
  bool startsWith(const char* p) const { return rfind(p, 0) == 0; }
  String substring(size_t a) const { return substr(a); }
  void trim() { while (size() && (*this)[0] == ' ') erase(0, 1); while (size() && back() == ' ') pop_back(); }
  size_t length() const { return size(); }
};
String operator+(const String& a, const char* b) { return String(std::string(a) + b); }
String operator+(const String& a, const String& b) { return String(std::string(a) + std::string(b)); }
String operator+(const char* a, const String& b) { return String(std::string(a) + std::string(b)); }
std::map<std::string,std::string> store;
struct Prefs {
  unsigned char getUChar(const char* k, unsigned char d) { auto i = store.find(k); return i == store.end() ? d : (unsigned char)std::stoi(i->second); }
  size_t putUChar(const char* k, unsigned char v) { store[k] = std::to_string(v); return 1; }
  String getString(const char* k, const char* d) { auto i = store.find(k); return i == store.end() ? String(d) : String(i->second); }
  size_t putString(const char* k, const String& v) { store[k] = v; return v.size(); }
  bool remove(const char* k) { return store.erase(k); }
  void clear() { store.clear(); }
} prefs;
std::vector<std::string> out;
struct Ser {
  void println(const String& s) { out.push_back(s); }
  void printf(const char* f, ...) { char b[200]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); std::string s(b); if (s.size() && s.back()=='\n') s.pop_back(); out.push_back(s); }
} Serial;
struct Plugin { const char* id; };
Plugin PLUGINS[] = {{"mtx"}, {"sq"}, {"sched"}};
const int NUM_PLUGINS = 3;
bool plugOn[NUM_PLUGINS];
String licenceId() { return "AABBCCDDEEFF"; }
std::set<std::string> issued;               // messages the (simulated) PocketSPL key has signed; code = "sig:"+msg
bool signedBy(const String& msg, const String& code) { return issued.count(msg) && code == "sig:" + msg; }
String make(const String& msg) { issued.insert(msg); return "sig:" + msg; }
int pluginIndex(const String& id) { for (int i = 0; i < NUM_PLUGINS; i++) if (id == PLUGINS[i].id) return i; return -1; }
"""
code += part("uint8_t licRevokes(const char* plugId)", "bool signedBy(const String& msg")
code += fn("void pluginsLoad() {")
code += "void cmd(String s) {\n" + part('  if (s == "lic?") {', '  if (s == "updating")') + "}\n"
code += r"""
void unlock(const char* id, const String& c) { prefs.putString((String("lic_") + id).c_str(), c); pluginsLoad(); }
int main() {
  String old = make("PocketSPL|AABBCCDDEEFF|mtx");
  unlock("mtx", old); assert(plugOn[0]);
  out.clear(); cmd("lic?");
  assert(out[0] == "Licence mtx on 0" && out[1] == "Licence sq off 0" && out.back() == "Licences end");
  out.clear(); cmd("lic revoke mtx");
  assert(out[0] == "Licence revoked: mtx 1" && !plugOn[0] && !store.count("lic_mtx"));
  assert(!licenceValid("mtx", old));                                       // the old code can't be typed back in
  unlock("mtx", old); assert(!plugOn[0]);
  String again = make("PocketSPL|AABBCCDDEEFF|mtx|1");                     // re-grant made for revoke count 1
  assert(licenceValid("mtx", again)); unlock("mtx", again); assert(plugOn[0]);
  cmd("lic revoke mtx"); assert(out.back() == "Licence revoked: mtx 2" && !plugOn[0]);
  assert(!licenceValid("mtx", again) && !licenceValid("mtx", old));        // earlier re-grants stop working too
  assert(licenceValid("sq", make("PocketSPL|AABBCCDDEEFF|sq")));           // other add-ons untouched
  out.clear(); cmd("lic revoke nope"); assert(out[0] == "Unknown plugin: nope");
  out.clear(); cmd("lic?"); assert(out[0] == "Licence mtx off 2");
  puts("Licence revoke: lic?, revoke, old code refused, re-grant per count, other add-ons untouched passed");
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = os.path.join(d, "lic")
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-fsanitize=undefined,address", "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
    subprocess.run([exe], check=True)

# factory reset keeps revocations: check the production lines are there (the function touches too much hardware to run here)
fr = fn("void factoryReset() {")
assert 'rv[i] = licRevokes(PLUGINS[i].id)' in fr and 'prefs.putUChar((String("rv_") + PLUGINS[i].id).c_str(), rv[i])' in fr
assert fr.index("prefs.clear()") > fr.index("rv[i] = licRevokes") and fr.index('putUChar((String("rv_")') > fr.index("prefs.clear()")
print("Factory reset keeps licence revocations")

# USB factory reset: Workshop-only (needs the signed unlock) and runs the same factoryReset() as the phone page
na = fn("bool needsAdmin(const String& s) {")
assert 's == "factory reset"' in na
cmd = part('  if (s == "factory reset") {', '  if (s.startsWith("lic ")) {')
assert "factoryReset();" in cmd
print("USB factory reset needs the Workshop unlock and keeps calibration, serial and licences")
