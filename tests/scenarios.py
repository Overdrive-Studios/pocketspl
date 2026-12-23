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
#include <cstdint>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>
using String=std::string;
using std::min;
using std::max;
struct Console { void println(String){} } Serial;
[[maybe_unused]] static void updateTried(const String&){}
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
control += part("uint32_t pinBlockAt =", "// Is this request coming from another website")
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

network = common.replace("struct Console {", "struct Console { void printf(const char*,...){}") + r"""
#define substring substr
bool wifiOn=true, allowAP=false, wiredModel=false;
uint32_t lastApAttempt;
String apName="meter",joinIp,joinMask,joinGw;
int apCalls,remembered,retries,shares;
bool shareAfterJoin=false;
void requestDisplayWiFi(){++shares;}
constexpr int WL_CONNECTED=1,MALLOC_CAP_INTERNAL=0;
int staReason=0;
bool joinCompat=false,joinCompatTried=false;
String joinLog(){return "none";}
int heap_caps_get_free_size(int){return 1;}
int heap_caps_get_largest_free_block(int){return 1;}
struct Radio {
  bool connected=false;
  int status(){return connected;}
  void disconnect(){connected=false;}
  int again=0,phones=0; void reconnect(){++again;} int softAPgetStationNum(){return phones;}
  bool autoRe=true;
  void setAutoReconnect(bool on){autoRe=on;}
  bool sleepOn=true;
  void setSleep(bool on){sleepOn=on;}
  Radio& localIP(){return *this;}
  String toString(){return "192.168.1.2";}
} WiFi;
"""
network += part("const int MAX_NETS =", "String jsonEsc(const String& in) {")
network += r"""
void startAP(bool){lastApAttempt=millis();++apCalls;apOn=allowAP;}
void stopAP(){apOn=false;}
void toast(String,String,int){}
void rememberNet(String,String,String,String,String){++remembered;}
void startMdns(){}
void tryJoin(String,String,String,String,String){++retries;joinT0=millis();}
void tryJoinSaved(int){++retries;joinT0=millis();}
String joinWhy(){return "timeout";}
"""
network += "void homeTick(uint32_t){}\n" + fn("void netService(uint32_t now) {")
network += r"""
void advance(uint32_t dt){nowMs+=dt;netService(nowMs);}
int main(){
  nowMs=UINT32_MAX-10000;
  netMode=NET_AP; lastApAttempt=nowMs;
  advance(4999);assert(!apCalls);
  advance(1);assert(apCalls==1 && !apOn);
  allowAP=true; advance(5000); assert(apOn);
  netMode=NET_JOINING;joinFromPhone=true;shareAfterJoin=true;joinT0=nowMs;staReason=15;
  advance(JOIN_TIMEOUT_MS+1);
  assert(retries==1 && joinCompat && joinCompatTried && apOn);      // first: WPA2-only retry, own WiFi kept
  advance(JOIN_TIMEOUT_MS+1);
  if(!strcmp(BOARD_FLASH,"8MB")){
    assert(retries==2 && !apOn && joinStaFallback);
    advance(JOIN_TIMEOUT_MS+1);
  }
  assert(netMode==NET_AP && !remembered && apOn && !shares && !shareAfterJoin);shareAfterJoin=true;
  {                                                // network not found: no WPA2 retry, straight to the next step
    int r0=retries; joinCompat=joinCompatTried=false; joinStaFallback=true; staReason=201;
    netMode=NET_JOINING;joinFromPhone=true;joinT0=nowMs; advance(JOIN_TIMEOUT_MS+1);
    assert(retries==r0 && !joinCompatTried && netMode==NET_AP && apOn); shareAfterJoin=true;
  }
  netMode=NET_JOINING;joinFromPhone=true; WiFi.connected=true; WiFi.autoRe=false; WiFi.sleepOn=false;
  advance(1); assert(netMode==NET_STA && remembered==1 && shares==1 && !shareAfterJoin && WiFi.autoRe && (apOn || wiredModel || WiFi.sleepOn));
  advance(AP_LINGER_MS-1);assert(apOn);
  advance(1);assert(!apOn);
  WiFi.connected=false;
  advance(1);advance(NET_LOST_MS+1);assert(apOn);
  WiFi.connected=true;advance(1);advance(AP_LINGER_MS);assert(!apOn);
  WiFi.connected=false; for(int i=0;i<1000;i++)advance(1000); assert(WiFi.again==3);              // gone for good: asked again every 5 min
  WiFi.phones=1; for(int i=0;i<1000;i++)advance(1000); assert(WiFi.again==3); WiFi.phones=0;     // not while a phone is on its own WiFi
  WiFi.connected=true;advance(1);advance(AP_LINGER_MS);assert(!apOn);
  printf("%s AP retry, WPA2-only retry, phone join timeout, not-found, reconnect and linger passed\n",BOARD_FLASH);
}
"""
for board in ("4MB","8MB"):
    run('#define BOARD_FLASH "'+board+'"\n'+network)

route = Path("firmware/PocketSPL/ImageRoute.h").read_text().replace("#pragma once","")+"\nImageRoute imageRoute;\n"
upload = common + route + r"""
// Stub crypto primitives here to exercise the activation gates deterministically.
#define SIGN_VERSION "2.1.11"
#define FW_VERSION "2.1.6"
bool signMeter=false,productLocked=false;
String approvalMode;
bool curSign=false;   // which handler is under test: every model now needs a signed approval
struct mbedtls_sha256_context {};
void mbedtls_sha256_init(mbedtls_sha256_context*){}
void mbedtls_sha256_free(mbedtls_sha256_context*){}
int mbedtls_sha256_starts(mbedtls_sha256_context*,int){return 0;}
int mbedtls_sha256_update(mbedtls_sha256_context*,uint8_t*,size_t){return approvalMode=="hashError";}
int mbedtls_sha256_finish(mbedtls_sha256_context*,uint8_t*d){memset(d,approvalMode=="damaged"?1:0,32);return 0;}
bool signedBy(String msg,String sig){
 return approvalMode!="invalid" && sig==String(86,'a') && msg.find(curSign?"PocketSPL|SIGN|3.0.0|":"PocketSPL|FW|3.0.0|8MB|")==0;
}
int verCmp(const String& a,const String& b){return a.compare(b);}
enum Status {UPLOAD_FILE_START,UPLOAD_FILE_WRITE,UPLOAD_FILE_END,UPLOAD_FILE_ABORTED};
struct HTTPUpload {Status status;uint8_t* buf;size_t currentSize;};
struct Http {
  HTTPUpload req{};
  String size,key="test";
  HTTPUpload& upload(){return req;}
  String arg(String k){if(k=="approval") return approvalMode=="missingProof"?"":String(86,'a');
    if(k=="digest")return String(64,'0');
    if(k=="release")return approvalMode=="old"?"1.0.0":"3.0.0";
    return k=="k"?key:k=="size"?size:"";}
} web,server;
struct Updater {
  size_t remaining=0;
  int commits=0;
  bool error=false;
  bool begin(size_t n){remaining=n;return n<=3342336;}
  size_t write(uint8_t*,size_t n){
    if(error || n>remaining)return 0;
    remaining-=n;return n;
  }
  void abort(){remaining=0;}
  bool end(){if(remaining)return false;++commits;return true;}
  String errorString(){return "error";}
} Update;
namespace display {
String updKey="test";
void updPaint(){}
bool validVer(const String&){return true;}
using ::verCmp;
"""
upload += part("bool updating = false,", "void cors()",sign)
upload += part("size_t firmwareLength(", "void updDone() {",sign)
upload += r"""
}
#define MODEL_NO "PS-1"
#define BOARD_FLASH "8MB"
String updToVer;
bool validVersion(String){return true;}
bool fromOwnPage(){return true;}
bool pinOk(){return server.key=="test";}
struct Slot{size_t size=3342336;} slot;
Slot* esp_ota_get_next_update_partition(void*){return &slot;}
enum {C_RED,C_ACCENT};
void drawUpdateScreen(String,String,int,int){}
"""
upload += part("bool updBusy = false,", "String updToVer;")
upload += part("size_t firmwareLength(", "// ================= Automatic updates")
upload += r"""
int main(){
  for(bool isSign:{false,true}){
    Http& h=isSign?web:server;
    auto send=[&](Status st,uint8_t* p=nullptr,size_t n=0){
      h.req={st,p,n};
      if(isSign) display::updUpload();else handleUpdateUpload();
    };
    for(bool builtIn:{false,true}){
    productLocked=isSign&&builtIn; signMeter=!isSign&&builtIn; curSign=isSign;
    for(String mode:{"missingProof","old","invalid","hashError","damaged","ok","locked","missing","short","over","wrong","abort","write","ok"}){
      approvalMode=mode;
      int before=Update.commits;
      String image(1,char(0xe9));
      image+=isSign?"POCKETSPL-FW SIGN ":"POCKETSPL-FW PS-1 POCKETSPL-FLASH 8MB;";
      if(mode=="wrong")image=isSign?"meter":"POCKETSPL-FW PS-1 POCKETSPL-FLASH 4MB;";
      h.key=mode=="locked"?"bad":"test";
      h.size=mode=="missing"?"":std::to_string(image.size()+(mode=="short")-(mode=="over"));
      Update.error=mode=="write";
      send(UPLOAD_FILE_START);
      for(char& c:image)send(UPLOAD_FILE_WRITE,(uint8_t*)&c,1);
      send(mode=="abort"?UPLOAD_FILE_ABORTED:UPLOAD_FILE_END);
      assert((isSign?display::updOk:updOk)==(mode=="ok"));
      assert(Update.commits==before+(mode=="ok"));
    }
  }
  }
  puts("Both manual upload handlers passed simulated callback sequences");
}
"""
upload=upload.replace("String((unsigned long)updTotal)","std::to_string(updTotal)").replace("approvedDigest.equalsIgnoreCase(hex)","approvedDigest==hex").replace("int verCmp(const String&,const String&);","")
run(upload)

panel = common.replace("using String=std::string;", r"""
struct String : std::string {
  using std::string::string;
  String(std::string s):std::string(s){}
  int indexOf(const String& s) const {auto pos=find(s);return pos==npos?-1:(int)pos;}
  bool startsWith(const char* s,int i) const {return compare(i,strlen(s),s)==0;}
  String substring(int i,int end) const {return substr(i,end-i);}
  float toFloat() const {return strtof(c_str(),nullptr);}
};
""")
panel += part("float jNum(", "uint32_t toastUntil",sign)
panel += fn("void takeReading(",sign)
panel += r"""
int main(){
  nowMs=UINT32_MAX-1500;
  takeReading(R"({"now":90,"amb":90,"red":98})");
  assert(show==S_LEVEL && held==1 && haveLevel);
  takeReading(R"({"now":98,"amb":90,"red":98})");assert(held==2 && displayDb==98);
  nowMs+=2000;takeReading(R"({"now":80,"amb":90,"red":98})");assert(held==2);
  ++nowMs;takeReading(R"({"now":80,"amb":90,"red":98})");assert(held==0);
  takeReading(R"({"fault":true,"now":110})");assert(show==S_FAULT);
  takeReading(R"({"standby":true})");assert(show==S_STANDBY);
  takeReading(R"({"now":null,"amb":90,"red":98})");assert(!haveLevel && held==-1);
  takeReading(R"({"now":99})");assert(show==S_NOSIG);
  takeReading(R"({"now":99,"amb":98,"red":90})");assert(show==S_NOSIG);
  takeReading(R"({"now":nan,"amb":90,"red":98})");assert(!haveLevel);
  for (int i=0;i<600;i++) {
    nowMs+=100;
    takeReading(i%2 ? R"({"now":63,"amb":90,"red":98})" : R"({"now":64,"amb":90,"red":98})");
    if (i>=5) assert(displayDb==63.5f && lroundf(displayDb)==64);
  }
  for (int i=0;i<6;i++) { nowMs+=100; takeReading(R"({"now":63,"amb":90,"red":98})"); }
  assert(displayDb==63);
  nowMs+=100;takeReading(R"({"now":65,"amb":90,"red":98})");assert(displayDb==65);
  nowMs+=100;takeReading(R"({"now":99,"amb":90,"red":98})");assert(displayDb==99 && held==2);
  nowMs+=600;takeReading(R"({"now":62,"amb":63,"red":64})");assert(displayDb==62);
  nowMs+=100;takeReading(R"({"now":64,"amb":63,"red":64})");assert(held==2);
  nowMs+=600;takeReading(R"({"now":63.2,"amb":63,"red":64})");
  nowMs+=100;takeReading(R"({"now":63.8,"amb":63,"red":64})");
  assert(displayDb==63.5f);
  puts("Six-reading display average, 600 alternating samples, gaps and fast attack passed");
  puts("Stage sign threshold, hold rollover, fault, standby and null passed");
}
"""
run(panel)

mixers = common + r"""
using std::isfinite;
template<typename T> T constrain(T v,T low,T high){return std::clamp(v,low,high);}
"""
mixers += part("float x32ToDb(float f) {","// ---- addresses ----")
mixers += part("int oscPad(", "// ---- MIDI over TCP")
mixers += part("struct PluginDef {","String licenceId() {")
mixers += part("int pluginIndex(const String& id) {","// ================= PLUGIN: Yamaha")
mixers += fn("int b64urlDecode(const String& in, uint8_t* out, int max) {")
mixers += r"""
int main(){
  assert(NUM_PLUGINS==7);
  for(int i=0;i<NUM_PLUGINS;i++){
    const char* name=PLUGINS[i].id;
    assert(pluginIndex(name)==i && !pluginActive(name));
    plugOn[i]=true;
    assert(pluginActive(name));
  }
  assert(!pluginActive("unknown"));
  uint8_t code[64]={};
  assert(b64urlDecode("AQID",code,3)==3 && code[0]==1 && code[2]==3);
  assert(b64urlDecode("AQID",code,2)==-1 && b64urlDecode("?",code,64)==-1);
  for(int i=1;i<=127;i++){
    assert(quFromDb(quToDb(i))==i);
    assert(dlFromDb(dlToDb(i))==i);
  }
  for(int i=0;i<=1023;i++){
    float f=i/1023.f;
    assert(fabs(x32FromDb(x32ToDb(f))-f)<0.00001);
  }
  uint8_t packet[64];
  for(size_t len=1;len<=80;++len){
    String address="/"+String(len-1,'a');
    for(size_t capacity=0;capacity<=64;++capacity){
      memset(packet,0xaa,sizeof(packet));
      size_t n=oscMsg(packet,capacity,address,true,0.75f);
      if(len>48 || capacity<((len+4)&~size_t(3))+8) {
        assert(n==0);
        for(auto byte:packet) assert(byte==0xaa);
      } else {
        String got; float value;
        assert(n<=capacity && oscParseFloat(packet,n,got,value));
        assert(got==address && value==0.75f);
      }
    }
  }
  puts("Plugin lookup, base64 limits, mixer level round trips and OSC bounds passed");
}
"""
run(mixers)

# Exercise the actual retention, delete and activation branches with failing peripherals.
failure = common + r"""
struct Disk {
 size_t total=100,used=99;
 bool fail=false;
 std::vector<String> removed;
 size_t totalBytes(){return total;}
 size_t usedBytes(){return used;}
 bool remove(String path){removed.push_back(path); if(fail)return false;
   if(path.find(".bin")!=String::npos) used-=10;
   return true;}
} LittleFS;
String logNamePath(uint32_t id){return std::to_string(id);}
int scans=0;
int listLogs(uint32_t *p,int){scans++;p[0]=2;p[1]=1;return 2;}
""" + fn("bool removeLog(") + fn("void makeRoom(size_t need) {") + r"""
struct Updater {
 int ends=0,aborts=0;
 bool success=true;
 bool end(){++ends;return success;}
 void abort(){++aborts;}
 const char* errorString(){return "error";}
} Update;
struct Hash {bool valid=true;bool equalsIgnoreCase(const char*){return valid;}};
struct Release {long size=12;Hash sha;String v="test";} r;
""" + route + r"""
bool signMeter=false;
struct Tag {bool seen=true;} tagModel,tagFlash;
bool lastFrameOk=true;
int C_RED=0;
void drawUpdateScreen(const char*,const char*,int,int){}
void autoSay(String){}
bool activate(bool hashOk=true,long got=12){
 const char* hex="";
""" + part("  const char* why = !hashOk", "  char when[24]") + r"""
 return true;
}
int main(){
 auto &d=LittleFS;
 assert(!removeLog(0));makeRoom(1);makeRoom(101);
 d.total=0;makeRoom(10);d.total=98;makeRoom(10);
 assert(!scans && d.removed.empty());
 d.total=100;d.fail=true;makeRoom(15);
 assert(d.removed.size()==1 && d.removed.front()=="/log1.bin");
 d.fail=false;d.removed.clear();makeRoom(10);
 assert(d.removed.size()==2 && d.removed.back()=="1");
 assert(!activate(false));assert(!activate(true,11));assert(!activate(true,13));
 r.sha.valid=false;assert(!activate());r.sha.valid=true;
 tagModel.seen=false;assert(!activate());tagModel.seen=true;
 tagFlash.seen=false;assert(!activate());tagFlash.seen=true;
 assert(Update.ends==0 && Update.aborts==6);
 Update.success=false;assert(!activate());Update.success=true;assert(activate());
 assert(Update.ends==2 && Update.aborts==7);
}
"""
run(failure)
print("Retention, delete failure and OTA activation gates passed")

display = common + r"""
struct Adafruit_GFX {
 int rotation=0;
 Adafruit_GFX(int w,int h){assert(w==64 && h==32);}
 virtual void drawPixel(int16_t,int16_t,uint16_t)=0;
 virtual void fillScreen(uint16_t)=0;
 virtual ~Adafruit_GFX()=default;
};
constexpr int PROTOMATTER_OK=0;
struct Adafruit_Protomatter {
 uint32_t frames=0;
 uint32_t getFrameCount(){auto count=frames;frames=0;return count;}
 bool missing=false;
 int h=64,err=0,shown=0;
 uint16_t data[4096]={};
 uint16_t* getBuffer(){return missing?nullptr:data;}
 int width(){return 64;}
 int height(){return h;}
 int begin(){return err;}
 void show(){++shown;}
 uint16_t color565(uint8_t,uint8_t,uint8_t){return 123;}
};
""" + part("class VisiblePanel :", "VisiblePanel matrix;",sign) + r"""
int main(){
 Adafruit_Protomatter d;
 VisiblePanel v;
 d.missing=true;assert(!v.start(d,false));
 d.missing=false;d.err=1;assert(!v.start(d,false));
 v.fillScreen(7);v.drawPixel(1,1,9);v.show();assert(!d.shown && !d.data[65]);
 d.err=0;assert(!v.start(d,true));
 for(bool legacy:{false,true}){
   d.h=legacy?32:64;
   std::fill_n(d.data,4096,999);
   assert(v.start(d,legacy));
   for(int r:{0,2}){
     v.rotation=r;
     v.fillScreen(77);
     for(int i=0;i<2048;i++)assert(d.data[i]==77);
     for(int y=0;y<32;y++)for(int x=0;x<64;x++)v.drawPixel(x,y,y*64+x);
     v.drawPixel(-1,1,666);v.drawPixel(64,0,666);v.drawPixel(0,-1,666);v.drawPixel(0,32,666);
     v.show();
     for(int i=0;i<2048;i++)assert(d.data[i]==(r?2047-i:i));
     for(int i=2048;i<4096;i++)assert(d.data[i]==(legacy?999:0));
   }
 }
 assert(d.shown==4);
 v.darkForUpdate();
 assert(d.shown==6);
 for(int i=0;i<2048;i++)assert(!d.data[i]);
 v.fillScreen(77);v.show();assert(d.shown==7);
 nowMs=UINT32_MAX-500;
 d.frames=999;
 assert(v.start(d,true) && d.frames==0);
 d.frames=480;
 assert(v.sampleRefresh(nowMs+1999)==0 && d.frames==480);
 assert(v.sampleRefresh(nowMs+2000)==240 && d.frames==0);
 assert(v.sampleRefresh(nowMs+3000)==240);
 assert(v.sampleRefresh(nowMs+4000)==0);
}
"""
assert 'addrPins[] = {45, 36, 48, 35, 21}' in sign
assert 'legacyPanel ? 4 : 5, addrPins' in sign
assert 'panel(64, legacyPanel ? 6 : 4, 1,' in sign
for channel in (110, 150, 255):
    levels = [(channel * k // 255) >> 4 for k in (60,110,170,255)]
    assert min(levels) > 0 and len(set(levels)) == 4
run(display)
print("Sign allocation failure, clipping, fill, 2048 pixels both rotations and both scans passed")
