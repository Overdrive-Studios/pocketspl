"""Things that went wrong in daily use, run with the meter's own code. METER=<other .ino> runs them on another version."""
import os, re, subprocess, tempfile
from pathlib import Path
m = Path(os.environ.get("METER", "firmware/PocketSPL/PocketSPL.ino")).read_text()
def fn(start):
    a = m.index(start); return m[a:m.index("\n}", a) + 2] + "\n"
def part(a, b):
    i = m.index(a); return m[i:m.index(b, i)]
bad = []
def run(name, code, flags=()):
    with tempfile.TemporaryDirectory() as d:
        exe = os.path.join(d, "t")
        subprocess.run(["c++", "-std=c++17", "-w", "-fsanitize=undefined,address", *flags, "-x", "c++", "-", "-o", exe], input=code, text=True, check=True)
        r = subprocess.run([exe], capture_output=True, text=True)
        print(("ok    " if not r.returncode else "WRONG ") + name + ("" if not r.returncode else ": " + r.stderr.strip().split("\n")[0][-150:]))
        if r.returncode: bad.append(name)
base = r"""
#include <cassert>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <random>
#include <algorithm>
using std::min; using std::max;
uint32_t nowMs=0; uint32_t millis(){return nowMs;}
"""
# --- calibration: the 2 s settle, and only a real calibrator is accepted
tone = "bool calToneOk(" in m
filters = part("const int   FS =", "enum Weighting") + "enum{W_A,W_C,W_Z};\n" + part("struct Biquad {", "// ---------------- Display ----------------")
run("calibration waits 2 s for the calibrator to settle, started from the phone", base + r"""
enum{CAL_IDLE,CAL_SETTLE,CAL_MEASURE}; int calState; uint32_t calT0; double calSum,calA,calZ; uint64_t calN; float calLo,calHi; int audioLock;
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
int main(){ uint32_t now=100000; calT0=now+3; calState=CAL_SETTLE;   // the request came in just after this pass read the clock
""" + part("  if (calState == CAL_SETTLE &&", "  } else if (calState == CAL_MEASURE") + "  }\n  assert(calState==CAL_SETTLE); now=calT0+2001;\n" +
    part("  if (calState == CAL_SETTLE &&", "  } else if (calState == CAL_MEASURE") + "  }\n  assert(calState==CAL_MEASURE); }")
run("a loud room is not taken for the 94 dB calibrator", base + filters + ("" if tone else
  "bool calToneOk(float off,double,double,float,float){return fabsf(off)<=20.0f;}\n") + (part("const float CAL_MAX_OFF", "void startCal94()") if tone else "") + r"""
template<class F> bool cal(F src){ designFilters(); float a1=1-expf(-1/(TAU_FAST*FS)),f=0,lo=0,hi=0; double sum=0,A=0,Z=0; long n=0;
  for(auto q:{&filtA[0],&filtA[1],&filtA[2],&micEq[0],&micEq[1]}) q->z1=q->z2=0;
  for(long i=0;i<FS*7;i++){ float x=src(i),e=micEq[1].process(micEq[0].process(x)),a=e; for(auto&q:filtA)a=q.process(a);
    f+=a1*(a*a-f); if(i<FS*2)continue; sum+=x*x; A+=a*a; Z+=e*e; n++; if(i%256==0){ if(lo==0||f<lo)lo=f; if(f>hi)hi=f; } }
  float off=94-(10*log10(sum/n)+MIC_REF_DB); return calToneOk(off,A,Z,lo,hi); }
int main(){ std::mt19937 r(1); std::normal_distribution<float> g; auto amp=[](double db){return pow(10,(db-MIC_REF_DB)/20);};
  auto sine=[&](double hz,double db){ double k=amp(db)*sqrt(2); return [=](long i){return (float)(k*sin(2*M_PI*hz*i/FS));}; };
  for(double hz:{990.,1000.,1010.}) for(double db:{91.,94.,97.}) assert(cal(sine(hz,db)));
  { auto t=sine(1000,94); double n=amp(78); assert(cal([&](long i){return t(i)+(float)(n*g(r));})); }   // calibrator in a noisy workshop
  assert(!cal(sine(1000,114)));                                   // the calibrator's other setting
  assert(!cal(sine(250,94)));                                     // a 250 Hz one
  double n=amp(86); assert(!cal([&](long i){return (float)(n*g(r));}));                       // hiss
  float lp=0; assert(!cal([&](long i){lp+=0.02f*(g(r)-lp);return lp*(float)amp(92)*10;}));     // rumble / air con
  auto t=sine(1000,94); assert(!cal([&](long i){return i%48000<30000?t(i):t(i)*0.3f;}));      // held on badly / music
}""")
# --- the venue page's list of other meters
expr = re.search(r"peers\[k\]\.at = ([^;]+);", m)[1]
run("a meter just found on the WiFi stays on the list", base + "int main(){ for(uint32_t now=5000;now<5010;now++){ uint32_t at=%s; assert(!(now-at>180000UL)); } }" % expr)
# --- WiFi turned off by itself to save the battery
keep = re.search(r'prefs\.putBool\("wifi", (\w+)\);.*wofm', m)[1]
auto = m[m.index("wifiAutoMin && !wiredModel && netMode == NET_AP"):][:420]
run("WiFi that switched itself off is back on after a restart, whatever was pressed since", base + r"""
bool wifiOn=true, wifiKeep=true, saved=true;
int main(){ wifiOn=false;  /* wifiStop() */ """ + ("wifiKeep=false;" if "wifiKeep" in auto.split("}")[0] else "") + " saved=" + keep + "; assert(saved); }")
# --- limit alarm on the sign meter
loop = m[m.index("  // ---- Screen at ~10 Hz ----"):]
run("the limit alarm is worked out on a sign meter (PS-1S)", base + r"""
bool signMeter; int limit=0; void evalLimit(uint32_t){limit++;} void takeSnapshot(){}
int main(){ signMeter=true; uint32_t now=1; """ + "\n".join(l for l in loop.split("float db =")[0].split("\n") if "evalLimit" in l or "takeSnapshot" in l) + "\nassert(limit==1); }")
# --- alerts around the limit
if "alUnderSince" in m: extra = "uint32_t alUnderSince=0;"
else: extra = ""
run("hovering at the limit sends one alert, not a stream; a real drop sends one 'back under'", base + r"""
struct String:std::string{using std::string::string;String(const std::string&x):std::string(x){}String(int v):std::string(std::to_string(v)){}String(){}};
enum{W_A,W_C}; bool alOn=true,limOn=true,alBack=true,alBusy=false,alAlerted=false,limReady=true; int alResult=0,alHold=5,alRep=30,limState=0,limW=0,limWin=2,limDb=95;
uint32_t alOverSince=0,alLastAt=0; float limVal=95; String alLast,apName="m"; int over=0,back=0; bool fault=false;
""" + extra + r"""
#define constrain(x,a,b) std::min(std::max((x),(a)),(b))
bool micFaulty(){return fault;} void alertWhen(char*o,size_t){o[0]=0;}
bool sendAlert(const char*t,const char*,const char*){ (strstr(t,"back")?back:over)++; return true; }
""" + fn("void alertTick(uint32_t now) {") + r"""
void run(int secs,int kind){ for(int i=0;i<secs;i++){ nowMs+=1000; limState=kind==2?(i%4?2:1):kind; alertTick(nowMs);} }
int main(){ nowMs=5000; run(29*60,2); assert(over==1&&back==0); run(50,1); assert(back==0); run(30,1); assert(back==1&&over==1);
  run(4*60,2); assert(over==1); run(120,0); run(4*60,2); assert(over==1);  // under for 2 min: the 5 minutes start again
  run(2*60,2); assert(over==2); run(31*60,2); assert(over==3); }""")
# --- installed meter finds its network again
if "void homeTick(" in m:
    run("an installed meter joins again when the router comes back after a power cut", base + r"""
struct String:std::string{using std::string::string;}; enum{NET_OFF,NET_JOINING,NET_STA,NET_AP}; enum{WIFI_AP=2,WIFI_AP_STA=3}; enum{CAL_IDLE};
const int MAX_NETS=3; const int WIFI_SCAN_RUNNING=-1; String netSsid[3]={"Venue"}; bool wiredModel=true,joinSaved=true,apOn=true; int netMode=NET_AP,calState=0,mode=0,joins=0,scans=0;
struct{ int st=0,left=0; bool up=false; int softAPgetStationNum(){return st;} int scanComplete(){ return left-->0?-1:(up?2:1);} void scanDelete(){} int scanNetworks(bool){scans++;left=5;return -1;}
  String SSID(int k){return k==1?"Venue":"Next door";} } WiFi;
void wifiMode(int m){mode=m;} void stopAP(){apOn=false;} void startAP(bool){apOn=true;} bool beginJoinSaved(){joins++;netMode=NET_JOINING;return true;}
""" + fn("bool netSavedSeen(") + fn("void homeTick(") + r"""
void go(int secs){ for(int i=0;i<secs*10;i++){ nowMs+=100; homeTick(nowMs);} }
int main(){ go(300); assert(scans>=3&&scans<=5&&!joins&&apOn&&mode==WIFI_AP);     // router still off: looks, stays reachable
  WiFi.up=true; WiFi.st=1; go(300); assert(!joins);                                   // a phone is on it: left alone
  WiFi.st=0; go(70); assert(joins==1);                                                 // back: joined within about a minute
  int n=0; for(int i=0;i<7200;i++){ if(netMode==NET_JOINING){netMode=NET_AP;apOn=true;n++;} go(1);} assert(n>=3&&n<=8);   // password changed: tries less and less
  netMode=NET_STA; go(5); netMode=NET_AP; apOn=true; int j=joins; go(70); assert(joins==j+1);     // worked once: quick again
  joinSaved=false; netMode=NET_AP; apOn=true; j=joins; go(4000); assert(joins==j); joinSaved=true;
  wiredModel=false; go(4000); assert(joins==j); }""")
else: print("WRONG an installed meter joins again when the router comes back: no such code"); bad.append("rejoin")
# --- spreadsheet times: saved time zone, on a meter no phone has set the time zone on since it started
times = "\n".join(re.findall(r"^\s+time_t t = \(time_t\)\(\(t0 \+ \(int64_t\)\(m \+ 1\).*\n\s+struct tm tmv;[^;]+;[^;]*;", m, re.M))
run("spreadsheet times are local time, daylight saving included", base + r"""
#include <ctime>
int tzOffsetMin=0; void t1(long long t0,const char*z,const char*want){ setenv("TZ",z,1); tzset(); uint32_t m=0; char b[40];
""" + times.split(";   //")[0].rstrip(";") + r"""; strftime(b,40,"%Y-%m-%d %H:%M",&tmv); assert(!strcmp(b,want)); }
int main(){ t1(1798027140000LL,"AEST-10","2026-12-23 22:00"); t1(1798027140000LL,"AEST-10AEDT,M10.1.0,M4.1.0/3","2026-12-23 23:00"); }""")
b = fn("void bootHoldWifiReset() {")
if "held >= 20000" not in b: print("WRONG a stuck button stops the meter starting"); bad.append("stuck")
else: print("ok    a stuck button can't stop the meter starting")
raise SystemExit(1 if bad else 0)
