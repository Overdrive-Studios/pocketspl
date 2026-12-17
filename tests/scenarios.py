"""Host scenarios using production functions against controlled peripherals."""
from pathlib import Path
import subprocess
import tempfile

meter, sign = [Path(f"firmware/{name}/{name}.ino").read_text()
               for name in ("PocketSPL", "PocketSPL-Sign")]

def part(a, b, src=meter):
    start = src.index(a)
    return src[start:src.index(b, start)] + "\n"

def fn(a, src=meter):
    return part(a, "\n}", src) + "}\n"

def run(code):
    with tempfile.TemporaryDirectory() as d:
        exe = d + "/scenarios"
        subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror",
                        "-fsanitize=undefined,address","-x","c++","-","-o",exe],
                       input=code,text=True,check=True)
        subprocess.run([exe],check=True)

common = r"""
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using String=std::string;
using std::min;
using std::max;
struct Console { void println(const char*){} } Serial;
uint32_t nowMs;
uint32_t millis(){return nowMs;}
"""
storage = common + r"""
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
bool fsOk=true,archivePending=false,standby=false,pendingMarkSet=false;
int micFlatSince=0;
bool micFaulty(){return micFlatSince!=0;}
char pendingMark[28]={};
float msqF[3]={},calOffset=0;
constexpr int W_A=0,W_C=1;
enum Failure { OK, OPEN, SHORT, CLOSE, CORRUPT, SAVE, ARCHIVE };
Failure fault;
using Data=std::vector<uint8_t>;
std::map<String,Data> disk;
enum Mode {FILE_WRITE,FILE_READ};
int writes;
struct File {
  Data* d;
  bool writing;
  size_t pos=0;
  operator bool() const{return d!=nullptr;}
  size_t size(){return d->size();}
  size_t write(const uint8_t* p,size_t n){
    if(fault==SHORT && n) --n;
    d->insert(d->end(),p,p+n);
    return n;
  }
  size_t read(uint8_t* p,size_t n){
    n=min(n,d->size()-pos);
    if(n) memcpy(p,d->data()+pos,n);
    pos+=n;
    return n;
  }
  void close(){
    if(writing && fault==CLOSE) d->pop_back();
    if(writing && fault==CORRUPT) d->back()^=1;
  }
};
struct Store {
  File open(String p, Mode mode){
    if(mode==FILE_WRITE){
      ++writes;
      if(fault==OPEN) return {nullptr,false};
      disk[p].clear();
    }
    return {disk.count(p)?&disk[p]:nullptr,mode==FILE_WRITE};
  }
  bool exists(String p){return disk.count(p);}
  bool rename(String src,String dst){
    if(!exists(src) || (fault==SAVE && src=="/cur.tmp") ||
       (fault==ARCHIVE && src=="/cur.bin")) return false;
    disk[dst]=disk[src];disk.erase(src);return true;
  }
  void remove(String p){disk.erase(p);}
} LittleFS;
struct Settings {
  uint32_t seq=0;
  uint32_t getUInt(String,int){return seq;}
  void putUInt(String,uint32_t v){seq=v;}
} prefs;
void makeRoom(size_t){}
int listLogs(uint32_t*,int){return 0;}
void removeLog(uint32_t){}
void archiveCurrentLog();
"""
storage += part("const int   FS =", "const float MIC_REF_DB") + part("const float MIC_REF_DB","\n")
storage += part("const int NIGHT_LOUD_DB10","\n") + part("const int NIGHT_QUIET_DB10","\n")
storage += part("const int ROLL_SECS =", "int tzOffsetMin =")
storage += part("void gigReset() {","void processAudio() {")
storage += part("double curMinMs =", "void handleLogJson() {")
storage += part("const int SAVED_LOGS =", "String readLogName(")
storage += part("uint32_t nightCheckedAt =", "// the last hour of the graph")
storage += r"""
int main(int argc,char** argv){
  assert(argc==2);
  String test=argv[1];
  if(test=="audio"){
    for(int i=0;i<60*FS/BUF_LEN;i++){
      float sum[]={BUF_LEN/1024.f,BUF_LEN/512.f,BUF_LEN/256.f};
      gigBlock(sum,BUF_LEN,0.1f);
    }
    assert(logTotal==1 && logSecs==60 && clockN==0);
    assert(logRec[0].laeq==929 && logRec[0].lceq==959);
    assert(fabs(doseSecs-60)<1e-8);
    micFlatSince=1;
    for(int i=0;i<60*FS/BUF_LEN;i++) gigBlock(nullptr,BUF_LEN,0);
    assert(logRec[1].laeq==LOG_NONE && markCount==1 && marks[0].sec==60);
    assert(fabs(doseSecs-60)<1e-8);
    gigReset();
    for(int i=1;i<=90000;i++){
      float v[]={float(i),float(i),float(i)};
      gigSecond(v);
      for(int k=0;k<3;k++){
        int n=min(i,ROLL_W[k]);
        assert(rollSum[k][0]==double(n)*(2*i-n+1)/2);
      }
    }
    uint32_t first;int nmk;
    assert(copyLog(logCopy,first,markCopy,nmk)==1440 && first==60);
    assert(logSecs==90000 && logTotal==1500);
    return 0;
  }
  if(test=="night"){
    logTotal=180;
    for(int i=0;i<180;i++) logRec[i].laeq=i<60?700:599;
    fault=ARCHIVE;
    for(int i=0;i<100;i++) checkNightOver();
    assert(writes==1 && !newLogRequested);
    fault=OK; ++logTotal; checkNightOver();
    assert(newLogRequested);
    return 0;
  }
  logTotal=1;markCount=1;logRec[0].laeq=950;
  assert(saveCurrentLog(true));
  Data old=disk["/cur.bin"];
  logRec[0].laeq=970;
  if(test=="close") fault=CLOSE;
  else if(test=="corrupt") fault=CORRUPT;
  else if(test=="short") fault=SHORT;
  else if(test=="open") fault=OPEN;
  else if(test=="rename") fault=SAVE;
  else if(test=="archive") fault=ARCHIVE;
  else if(test=="boot"){
    archivePending=true;fault=ARCHIVE;
    assert(!saveCurrentLog(true) && archivePending && disk["/cur.bin"]==old);
    fault=OK;
    assert(saveCurrentLog(true) && disk["/log2.bin"]==old);
    return 0;
  } else assert(false);
  assert(!finishSession() && !newLogRequested);
  if(fault!=ARCHIVE) assert(disk["/cur.bin"]==old);
  fault=OK;
  disk["/log1.bin"]=old;
  assert(finishSession() && newLogRequested && disk["/log1.bin"]==old);
  LogFileHdr h{};
  assert(readLogHdr(2,h,true) && logCopy[0].laeq==970);
}
"""
with tempfile.TemporaryDirectory() as d:
    exe=d+"/storage"
    subprocess.run(["c++","-std=c++17","-Wall","-Wextra","-Werror",
                    "-fsanitize=address,undefined","-x","c++","-","-o",exe],
                   input=storage,text=True,check=True)
    failed=[]
    for test in "audio open short rename archive boot night close corrupt".split():
        result=subprocess.run([exe,test])
        print(test,result.returncode,flush=True)
        if result.returncode: failed.append(test)
    assert not failed,failed

# Only the configured channel may contribute controller values. MIDI clock
# bytes can occur between any two bytes in a controller message.
control = common + r"""
struct Server {
  String pin;
  String arg(String){return pin;}
} server;
String lockPin="1234";
"""
control += part("uint32_t pinBlockAt =", "bool rejectCrossSite() {")
control += fn("bool validTopic(const String& t) {")
control += part("struct MidiIn {","void mixLoad() {")
control += r"""
int main(){
  assert(validPin("1234") && !validPin("123") && !validPin("12a4"));
  assert(validTopic("stage_2") && !validTopic("a b") && !validTopic(String(65,'x')));
  nowMs=UINT32_MAX-100;
  assert(!pinOk() && !pinFails);
  server.pin="9999";
  for(int i=0;i<3;i++) assert(!pinOk());
  server.pin="1234";
  assert(!pinOk()); nowMs+=999; assert(!pinOk()); ++nowMs;
  assert(pinOk() && !pinFails);
  puts("PIN rollover and alert topic checks passed"); fflush(stdout);
  MidiIn m;
  int count=0;
  auto cb=[&](int ch,int M,int L,int val,int fine){
    assert(ch==1 && M==42 && L==23 && val==75 && fine==255);
    ++count;
  };
  for(int b:{0xb1,99,42,98,23,6,0xf8,75}) m.feed(b,1,cb);
  assert(count==1);
  for(int b:{0xb2,99,45,98,22,0xb1,6,75}) m.feed(b,1,cb);
  assert(count==2);
  for(int b:{0xf0,1,2,0xf7,6,75}) m.feed(b,1,cb);
  assert(count==2);
  puts("MIDI running status, real-time and channel isolation passed");
}
"""
run(control)
