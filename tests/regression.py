"""Run from repository root with Python 3, Node and a C++17 compiler."""
import ast
import re
import subprocess
import tempfile
from pathlib import Path

meter, sign = [Path(f"firmware/{name}/{name}.ino").read_text()
               for name in ("PocketSPL", "PocketSPL-Sign")]

def extract(src, start, stop="\n}"):
    a = src.index(start)
    return src[a:src.index(stop, a) + len(stop)]

for integrated in (False, True):
    source=re.sub(r"(?m)^#ifdef POCKETSPL_INTEGRATED\n([\s\S]*?)^#endif[ \t]*$",lambda m: m[1].partition("#else\n")[0 if integrated else 2],meter)
    scripts = re.findall(r"<script>(.*?)</script>", source, re.S)
    assert len(scripts) == 3
    scripts[0] = "".join(ast.literal_eval(line.strip()) for line in
                         ('"' + scripts[0] + '"').splitlines() if line.strip())
    for js in scripts:
        subprocess.run(["node", "--check"], input=js, text=True, check=True)
    print("All three embedded scripts parse")

length = extract(meter, "size_t firmwareLength(")
assert length == extract(sign, "size_t firmwareLength(")
for source in (meter, sign):
    assert "Update.end(true)" not in source
    assert "UPDATE_SIZE_UNKNOWN" not in source
    assert "mbedtls_ecdsa_verify" in source
    assert "r.sha.equalsIgnoreCase(hex)" in source

cpp = r"""
#include <cassert>
#include <vector>
#include <algorithm>
using std::min;
#include <complex>
#include <cstdio>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
using String = std::string;
using std::isfinite;
bool newLogRequested, archivePending, writeOK, renameOK;
int attempts;
bool saveCurrentLog(bool) { return writeOK; }
void archiveCurrentLog() { ++attempts; archivePending = !renameOK; }
""" + extract(meter,"bool parseLogId(") + length + extract(sign, "struct SignTag {", "\n};") + extract(
    meter, "bool oscParseFloat(") + extract(meter, "bool finishSession() {") + extract(
    sign, "String htmlEsc(") + r"""
constexpr int FS=48000, W_A=0;
char pendingMark[28]="Show";
bool pendingMarkSet=true;
double secSum[3], doseE, doseSecs;
int secN;
float msqF[3], minMaxFA, minPeakC;
""" + extract(meter,"struct Biquad {","// ---------------- Display ----------------") + "\n" + extract(
    meter,"struct LogRec {","uint32_t logSecs = 0;") + extract(
    meter,"void gigGood(const float blockSum[3], int n, float peakC) {") + r"""
""" + extract(meter,"struct TagScan {","};") + extract(
    meter,"void scanTag(TagScan& s, const uint8_t* d, size_t n) {") + extract(
    meter,"const uint32_t LOG_MAGIC =", "uint16_t nmk, pad; };") + r"""
LogRec logCopy[LOG_MAX];
Marker markCopy[MARK_MAX];
std::vector<uint8_t> disk;
constexpr int FILE_READ=0;
struct File {
  size_t pos=0;
  operator bool() const {return true;}
  size_t size() {return disk.size();}
  void close() {}
  size_t read(uint8_t* out, size_t n) {
    n=min(n,disk.size()-pos);
    if(n) memcpy(out,disk.data()+pos,n);
    pos+=n;
    return n;
  }
};
struct FSStub { File open(const char*,int){return {};} } LittleFS;
""" + extract(meter,"bool readLogHdr(uint32_t id, LogFileHdr& h, bool loadData) {") + r"""
struct Console { int messages=0; void println(const char*) { ++messages; } } Serial;
bool standby=false;
int limState=1;
void tryStandby(bool want,uint32_t now) {
""" + extract(meter,"  static uint32_t failedAt = 0;","    standby = true; limState = 0;") + r"""
  }
}
template<size_t N> void checkTone(Biquad (&filters)[N]) {
  double energy=0;
  for(int i=0;i<2*FS;++i) {
    float x=sin(2*M_PI*1000*i/FS);
    for(auto& f:filters) x=f.process(x);
    if(i>=FS) energy+=x*x;
  }
  double gain=10*log10(2*energy/FS);
  printf("1 kHz gain %.6f dB\n",gain);
  assert(fabs(gain)<0.01);
}
int main() {
  for(String label:{"POCKETSPL-FLASH 4MB;","POCKETSPL-FLASH 8MB;","POCKETSPL-FW PS-1 "}) {
    for(size_t chunk=1;chunk<=label.size();++chunk) {
      TagScan t{label.data(),label.size(),{},0,false};
      for(size_t i=0;i<label.size();i+=chunk)
        scanTag(t,(const uint8_t*)label.data()+i,min(chunk,label.size()-i));
      assert(t.seen);
    }
  }
  LogFileHdr header{LOG_MAGIC,0,1,60,0,1,0}, read{};
  size_t full=sizeof(header)+sizeof(LogRec)+sizeof(Marker);
  disk.resize(full+1,255);
  memcpy(disk.data(),&header,sizeof(header));
  assert(!readLogHdr(1,read,true));
  disk.resize(full);
  assert(readLogHdr(1,read,true) && markCopy[0].text[24]==0);
  for(size_t n=full;n-->0;) {
    disk.resize(n);
    assert(!readLogHdr(1,read,true));
  }
  disk.resize(full);
  header.kept=UINT32_MAX;
  memcpy(disk.data(),&header,sizeof(header));
  assert(!readLogHdr(1,read,true));
  uint32_t id=99;
  for(auto bad: {"","-1","01"," 1","4294967296","2.bin","+1","12x"})
    assert(!parseLogId(bad,id) && id==99);
  assert(parseLogId("0",id) && !id);
  assert(parseLogId("4294967295",id) && id==UINT32_MAX);
  designFilters();
  checkTone(filtA); checkTone(filtC); checkTone(micEq);
  logSecs=751;
  float sums[3]={24,12,6};
  gigGood(sums,48,1);
  assert(markCount==1 && marks[0].sec==751 && !strcmp(marks[0].text,"Show"));
  assert(secN==48 && fabs(doseSecs-0.001)<1e-10);
  markCount=MARK_MAX; pendingMarkSet=true;
  gigGood(sums,48,1);
  assert(markCount==MARK_MAX);
  for (auto bad : {"", "0", "-1", "+2", "1.2", "1x", " 1", "99999999999"})
    assert(!firmwareLength(bad));
  assert(firmwareLength("3342336")==3342336);
  assert(htmlEsc("'&<>\"")=="&#39;&amp;&lt;&gt;&quot;");
  String tag="POCKETSPL-FW SIGN ";
  auto data=(const uint8_t*)tag.data();
  for (size_t i=0; i<tag.size(); ++i) {
    SignTag t;
    assert(!t.feed(data,i));
    assert(t.feed(data+i,tag.size()-i));
  }
  SignTag t;
  for(size_t i=0;i<tag.size();++i) assert(t.feed(data+i,1)==(i+1==tag.size()));
  SignTag wrong;
  assert(!wrong.feed((const uint8_t*)"POCKETSPL-FW SIGNX",18));
  uint8_t osc[]={'/','a',0,0,',','f',0,0,0x3f,0,0,0};
  float v; String a;
  for(int i=0;i<12;++i) assert(!oscParseFloat(osc,i,a,v));
  assert(oscParseFloat(osc,12,a,v) && v==0.5 && a=="/a");
  osc[6]='f'; assert(!oscParseFloat(osc,12,a,v)); osc[6]=0;
  for(uint32_t bits : {0x7fc00000u,0xff800000u,0xbf800000u,0x40000000u}) {
    for(int i=0;i<4;++i) osc[8+i]=bits>>(24-8*i);
    assert(!oscParseFloat(osc,12,a,v));
  }
  assert(!finishSession() && !attempts && !newLogRequested);
  writeOK=true;
  assert(!finishSession() && attempts==1 && !newLogRequested);
  renameOK=true;
  assert(finishSession() && attempts==2 && newLogRequested);
  newLogRequested=false;
  renameOK=false;
  uint32_t start=UINT32_MAX-10000;
  tryStandby(true,start);
  assert(!standby && attempts==3 && Serial.messages==1);
  renameOK=true;
  tryStandby(true,start+29999);
  assert(!standby && attempts==3);
  tryStandby(true,start+30000);
  assert(standby && attempts==4 && Serial.messages==2);
}
"""
with tempfile.TemporaryDirectory() as d:
    exe = str(Path(d) / "test")
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                    "-fsanitize=address,undefined", "-x", "c++", "-", "-o", exe],
                   input=cpp, text=True, check=True)
    subprocess.run([exe], check=True)
print("Firmware helper tests passed")
