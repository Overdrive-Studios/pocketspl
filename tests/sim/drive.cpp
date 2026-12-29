#include "meter.cpp"
#undef time
#include <random>
#include <fstream>
#include <set>
#include <unistd.h>
using std::string;
std::mt19937_64 rng(1); static uint32_t R(uint32_t n){return n?rng()%n:0;}
namespace sim{uint64_t us=0;int crit=0;int pin[64]={};int resetReason=1;std::map<string,Val> nvs;int nvsWrites=0;std::map<string,string> fs;long fsOps=0,fsCutAt=-1,fsWrites=0;bool fsFail=false;std::function<Net(const string&,const string&)> net;bool sigOk=false,gauge=true,ntp=false;float battV=3.9f,battPct=80,battRate=-3;int64_t realEpoch=1798027200000LL;uint64_t epochAt=0;
 float levelDb=70;int kind=0;bool micDead=false;uint64_t audioAt=0;bool inAudio=false,audioOn=false;long blocks=0;
 float noise[4096];int np=0;double ph=0;
 void tick(){ if(!audioOn||inAudio||crit)return; inAudio=true; while(audioAt<=us){ audioAt+=5333; blocks++; processAudio(); } inAudio=false; }

#ifdef PAIR
 void advance(uint64_t d){ pairWait(d); }   // two devices at once (pair.cpp): waiting lets the other one run
 void pass(uint64_t d){ uint64_t e=us+d;
#else
 void advance(uint64_t d){ uint64_t e=us+d;
#endif
  while(us<e){ uint64_t s=std::min<uint64_t>(e-us,5333); us+=s; tick(); } } }
SimSerial Serial,Serial1;SimESP ESP;SimFS LittleFS;SimWiFi WiFi;SimMDNS MDNS;SimUpdate Update;SimWire Wire;SPIClass SPI;
extern "C" size_t strlcpy(char*d,const char*s,size_t n){size_t l=strlen(s);if(n){size_t k=std::min(l,n-1);memmove(d,s,k);d[k]=0;}return l;}
uint32_t esp_random(){return rng();}
uint32_t esp_rom_crc32_le(uint32_t c,const uint8_t*b,uint32_t n){c=~c;while(n--){c^=*b++;for(int k=0;k<8;k++)c=c&1?c>>1^0xEDB88320:c>>1;}return ~c;}
static esp_partition_t P0{1507328,0},P1{3342336,0x10000},P2{3342336,0x340000};
const esp_partition_t*esp_partition_find_first(int,int s,const char*){return &P0;} const esp_partition_t*esp_ota_get_next_update_partition(void*){return &P2;} const esp_partition_t*esp_ota_get_running_partition(){return &P1;}
SemaphoreHandle_t xSemaphoreCreateMutex(){return new int(0);} int xSemaphoreTake(SemaphoreHandle_t m,uint32_t){int&x=*(int*)m;
#ifdef PAIR
 for(int i=0;x&&i<60000;i++)pairWait(1000);
#endif
 if(x){fprintf(stderr,"deadlock\n");abort();}x=1;return 1;} int xSemaphoreGive(SemaphoreHandle_t m){*(int*)m=0;return 1;}
int xTaskCreate(TaskFunction_t f,const char*n,int,void*a,int,TaskHandle_t*h){
#ifdef PAIR
 if(!strcmp(n,"sign-feed")){pairTask(n,f,a);return 1;}
#endif
 if(!strcmp(n,"alert"))f(a); if(h)*h=(void*)1; return 1;}
int xTaskCreatePinnedToCore(TaskFunction_t f,const char*n,int s,void*a,int p,TaskHandle_t*h,int){ if(!strcmp(n,"audio")){sim::audioOn=true;sim::audioAt=sim::us;return 1;} return xTaskCreate(f,n,s,a,p,h);}
int i2s_read(i2s_port_t,void*b,size_t n,size_t*got,uint32_t){ int32_t*o=(int32_t*)b; int k=n/4; float g=pow(10,(sim::levelDb-123.01)/20)*8388608.f; if(sim::kind==1)g*=1.41421356f;
 for(int i=0;i<k;i++){ float v; if(sim::micDead)v=0; else if(sim::kind==1){v=sin(sim::ph)*g;sim::ph+=2*M_PI*1000/48000;if(sim::ph>2*M_PI)sim::ph-=2*M_PI;} else {v=sim::noise[sim::np++&4095]*g;} o[i]=(int32_t)std::max(-8388608.f,std::min(8388607.f,v))*256; } *got=n; return 0;}
void SimWiFi::tick(){ if(!connAt)return; if(sim::us<connAt)return; connAt=0; for(auto&a:air)if(a.ssid==want){ if(a.pass==pw){conn=true;return;} WiFiEventInfo_t i{};i.wifi_sta_disconnected.reason=15; for(size_t k=0;k<ev.size();k++)if(evId[k]==ARDUINO_EVENT_WIFI_STA_DISCONNECTED)ev[k](0,i); return; } WiFiEventInfo_t i{};i.wifi_sta_disconnected.reason=201; for(size_t k=0;k<ev.size();k++)if(evId[k]==ARDUINO_EVENT_WIFI_STA_DISCONNECTED)ev[k](0,i); }
int esp_wifi_connect(){WiFi.connAt=sim::us+1500000;return 0;}
mdns_search_once_t mq;mdns_search_once_t*mdns_query_async_new(const char*,const char*,const char*,int,int,int,void*){return &mq;} static mdns_result_t mr;static mdns_txt_item_t mt{"pocketspl","PS-1"};static mdns_ip_addr_t ma;
bool mdns_query_async_get_results(mdns_search_once_t*,int,mdns_result_t**r,uint8_t*){ma.addr.type=0;ma.addr.u_addr.ip4.addr=IPAddress(192,168,1,77);ma.next=nullptr;mr={nullptr,(char*)"Other \"meter\"",(char*)"other",&mt,1,&ma};*r=&mr;return true;} void mdns_query_async_delete(mdns_search_once_t*){}
void configTime(long,int,const char*,const char*){} time_t simTime(time_t*t){int64_t v=sim::ntp?(sim::realEpoch+(int64_t)(sim::us-sim::epochAt)/1000)/1000:100;if(t)*t=v;return v;}
int SimWire::endTransmission(bool){return a==0x36&&sim::gauge?0:2;} int SimWire::requestFrom(uint8_t A,uint8_t n){rx.clear();if(A!=0x36||!sim::gauge)return 0;uint16_t v=reg==2?sim::battV/78.125e-6f:reg==4?sim::battPct*256:reg==0x16?(uint16_t)(int16_t)(sim::battRate/0.208f):0;rx.push_back(v>>8);rx.push_back(v);return 2;}
// storage with power cuts
string stateFile; void saveState(){ if(stateFile.empty())return; std::ofstream f(stateFile,std::ios::binary); auto w=[&](const string&s){uint32_t n=s.size();f.write((char*)&n,4);f.write(s.data(),n);}; w(std::to_string(sim::nvs.size())); for(auto&k:sim::nvs){w(k.first);w(string(1,k.second.t));w(k.second.b);} w(std::to_string(sim::fs.size())); for(auto&k:sim::fs){w(k.first);w(k.second);} }
bool loadState(){ std::ifstream f(stateFile,std::ios::binary); if(!f)return false; auto r=[&]{uint32_t n=0;f.read((char*)&n,4);string s(n,0);f.read(&s[0],n);return s;}; int n=stoi(r()); while(n--){string k=r(),t=r();sim::nvs[k]=Val{t[0],r()};} n=stoi(r()); while(n--){string k=r();sim::fs[k]=r();} return true; }
size_t sim::fsUsed(){size_t n=16384;for(auto&f:fs)n+=(f.second.size()+4095)/4096*4096+512;return n;}
bool sim::fsOp(){fsOps++; if(fsCutAt>=0&&fsOps>=fsCutAt){saveState();printf("POWER CUT at storage step %ld\n",fsOps);fflush(stdout);_exit(0);} return !fsFail;}
size_t File::write(const uint8_t*b,size_t n){if(!sim::fsOp()||!p||!p->w||sim::fsUsed()+p->data.size()+n>1507328){if(p)p->bad=true;return 0;}p->data.append((const char*)b,n);sim::fsWrites+=n;return n;}
void File::close(){if(!p||!p->open)return;if(p->w&&sim::fsOp()&&!p->bad)sim::fs[p->path]=p->data;p->open=false;} File File::openNextFile(){if(!p||p->pos>=p->list.size())return File();return LittleFS.open(String(p->list[p->pos++]));}
bool SimFS::remove(const String&s){sim::fsOp();return sim::fs.erase(s.s);} bool SimFS::rename(const String&a,const String&b){if(!sim::fsOp())return false;auto i=sim::fs.find(a.s);if(i==sim::fs.end())return false;string d=i->second;sim::fs.erase(i);sim::fs[b.s]=d;return true;}
File SimFS::open(const String&s,const char*m){File f;f.p=std::make_shared<File::S>();f.p->path=s.s;if(s=="/"){f.p->dir=true;for(auto&k:sim::fs)f.p->list.push_back(k.first);return f;}if(*m=='w'){if(!sim::fsOp())return File();f.p->w=true;return f;}auto i=sim::fs.find(s.s);if(i==sim::fs.end())return File();f.p->data=i->second;return f;}
// ---- JSON + UTF-8 check ----
struct J{const string&s;size_t i=0;bool ws(){while(i<s.size()&&strchr(" \t\r\n",s[i]))i++;return true;} bool lit(const char*l){size_t n=strlen(l);if(s.compare(i,n,l))return false;i+=n;return true;}
 bool str(){if(s[i]!='"')return false;i++;while(i<s.size()&&s[i]!='"'){unsigned char c=s[i];if(c<32)return false;if(c=='\\'){i++;if(!strchr("\"\\/bfnrtu",s[i]))return false;if(s[i]=='u')i+=4;i++;continue;}int n=c<0x80?1:c>=0xC2&&c<0xE0?2:c>=0xE0&&c<0xF0?3:c>=0xF0&&c<0xF5?4:0;if(!n)return false;for(int k=1;k<n;k++)if((s[i+k]&0xC0)!=0x80)return false;i+=n;}return i<s.size()&&s[i++]=='"';}
 bool num(){size_t a=i;if(s[i]=='-')i++;if(!isdigit(s[i]))return false;if(s[i]=='0'&&isdigit(s[i+1]))return false;while(isdigit(s[i]))i++;if(s[i]=='.'){i++;if(!isdigit(s[i]))return false;while(isdigit(s[i]))i++;}return i>a;}
 bool val(){ws();if(i>=s.size())return false;char c=s[i];if(c=='"')return str();if(c=='{'){i++;ws();std::set<string> keys;if(s[i]=='}'){i++;return true;}for(;;){ws();size_t a=i;if(!str())return false;if(!keys.insert(s.substr(a,i-a)).second){fprintf(stderr,"duplicate key %s\n",s.substr(a,i-a).c_str());return false;}ws();if(s[i++]!=':'||!val())return false;ws();if(s[i]==','){i++;continue;}return s[i++]=='}';}}
  if(c=='['){i++;ws();if(s[i]==']'){i++;return true;}for(;;){if(!val())return false;ws();if(s[i]==','){i++;continue;}return s[i++]==']';}}if(c=='t')return lit("true");if(c=='f')return lit("false");if(c=='n')return lit("null");return num();}
 bool ok(){return val()&&ws()&&i==s.size();}};
long reqs=0;
void WebServer::handleClient(){ if(q.empty()||!up)return; r=q.front();q.pop_front();res={};reqs++; H*h=nullptr;for(auto&x:hs)if(x.p==r.uri&&(x.m==HTTP_ANY||x.m==r.method)){h=&x;break;}
 if(h&&h->uf&&r.file.size()){ u.status=UPLOAD_FILE_START;u.currentSize=0;h->uf(); size_t n=r.abortUpload?r.file.size()/2:r.file.size(); for(size_t o=0;o<n;o+=1436){u.status=UPLOAD_FILE_WRITE;u.currentSize=std::min<size_t>(1436,n-o);memcpy(u.buf,&r.file[o],u.currentSize);h->uf();} u.status=r.abortUpload?UPLOAD_FILE_ABORTED:UPLOAD_FILE_END;h->uf(); if(r.abortUpload){last=res;return;} }
 if(h)h->f();else nf(); if(!res.sends){fprintf(stderr,"no reply to %s\n",r.uri.c_str());abort();} if(res.want!=0&&res.want!=(size_t)-1&&res.want!=res.body.size()){fprintf(stderr,"length wrong %s\n",r.uri.c_str());abort();} if(sim::crit){fprintf(stderr,"lock left\n");abort();}
 if(res.type=="application/json"){J j{res.body};if(!j.ok()){fprintf(stderr,"BAD JSON from %s at %zu: ...%s\n",r.uri.c_str(),j.i,res.body.substr(j.i>120?j.i-120:0,200).c_str());abort();}} last=res; if(r.out)*r.out=res; }
extern int bad,good;
#define CHECK(c,...) do{if(!(c)){printf("WRONG %s: ",#c);printf(__VA_ARGS__);puts("");bad++;}else good++;}while(0)
string get(const string&uri,std::map<string,string> a={},int m=HTTP_GET,string file=""){ sim::Req r;r.uri=uri;r.args=a;r.method=m;r.file=file;r.hdr["X-PSPL"]="1"; server.q.push_back(r); for(int i=0;i<50&&!server.q.empty();i++)loop(); if(!server.q.empty()){server.q.clear();CHECK(false,"no answer (WiFi off?) %s",uri.c_str());return "";} return server.last.body; }
void runFor(double s){uint64_t e=sim::us+(uint64_t)(s*1e6);while(sim::us<e)loop();}
string field(const string&j,const string&k){size_t a=j.find("\""+k+"\":");if(a==string::npos)return "";a+=k.size()+3;size_t b=j[a]=='"'?j.find('"',a+1)+1:j.find_first_of(",}]",a);return j.substr(a,b-a);}
extern int bad,good;
#define CHECK(c,...) do{if(!(c)){printf("WRONG %s: ",#c);printf(__VA_ARGS__);puts("");bad++;}else good++;}while(0)
void ppm(const string&f){std::ofstream o(f,std::ios::binary);o<<"P6 128 128 255\n";for(int i=0;i<16384;i++){uint16_t c=oled.on?oled.px[i]:0;char b[3]={(char)((c>>11)*255/31),(char)((c>>5&63)*255/63),(char)((c&31)*255/31)};o.write(b,3);}}
void serial(const string&s){for(char c:s)Serial.in.push_back(c);Serial.in.push_back('\n');}
#define CHECK(c,...) do{if(!(c)){printf("WRONG %s: ",#c);printf(__VA_ARGS__);puts("");bad++;}else good++;}while(0)
int bad=0,good=0;
void boot(){ std::normal_distribution<float> g; std::mt19937 r2(5); for(float&x:sim::noise)x=g(r2); double e=0;for(float x:sim::noise)e+=x*x; for(float&x:sim::noise)x/=sqrt(e/4096); setup(); }
void invariants(const char*w){ CHECK(wMode>=0&&wMode<=2&&rMode>=0&&rMode<NUM_R&&rMode!=R_RTA,"%s w%d r%d",w,wMode,rMode); CHECK(fabsf(calOffset)<=20,"%s cal %f",w,calOffset); CHECK(amberFrom<redFrom&&amberFrom>=50&&redFrom<=125,"%s %d %d",w,amberFrom,redFrom); CHECK(limDb>=60&&limDb<=125&&limWin>=0&&limWin<=2&&limGap>=1&&limGap<=20,"%s lim",w); CHECK(venCount>=0&&venCount<=VEN_MAX&&venAct<venCount&&venAct>=-1,"%s ven",w); CHECK(markCount<=MARK_MAX,"%s",w); CHECK(ssSecs>=10&&ssSecs<=3600,"%s",w); CHECK(!lockPin.length()||validPin(lockPin),"%s",w); CHECK(validApName(apName)&&validApPass(apPass),"%s ap",w); CHECK(validTopic(alTopic),"%s",w); CHECK(schN<=SCH_MAX,"%s",w); }
int fuzz(int seed,double secs); int screens(); int soak(); int cut(int); int story(); int venue(); int extras(int); int again();
#ifndef PAIR
int main(int c,char**v){ string m=v[1]; int seed=c>2?atoi(v[2]):1; rng.seed(seed); if(c>3)stateFile=v[3]; if(stateFile.size())loadState(); int r=0;
 try{ if(m=="fuzz")r=fuzz(seed,c>4?atof(v[4]):600); if(m=="screens")r=screens(); if(m=="soak")r=soak(); if(m=="cut")r=cut(c>4?atoi(v[4]):-1); if(m=="story")r=story(); if(m=="again")r=again(); if(m=="venue")r=venue(); if(m=="extras")r=extras(c>4?atoi(v[4]):1); }
 catch(sim::Restart&x){ saveState(); printf("restarted (%s)\n",x.why); } printf("%s seed %d: %d checks ok, %d wrong, %ld requests, %.0f s simulated\n",m.c_str(),seed,good,bad,reqs,sim::us/1e6); return r||bad?1:0; }
#endif
// ---------- random everything ----------
static const char* KEYS[]={
#include "keys.inc"
};
static const char* PATHS[]={
#include "paths.inc"
};
string val(){ static const char*V[]={"","0","1","2","3","4","5","-1","-0","10","15","50","60","85","95","99","100","125","126","255","256","300","1440","4294967295","4294967296","99999999999999999999","-2147483648","1e9","nan","inf","0x10","1,5"," 7 ","007","2.1.14","9.9.9","192.168.1.50","192.168.4.9","255.255.255.0","0.0.0.0","1.2.3","Venue","PocketSPL","a","Friday band","Caf\xC3\xA9 \xF0\x9F\x8E\xB8\xF0\x9F\x8E\xB8\xF0\x9F\x8E\xB8\xF0\x9F\x8E\xB8\xF0\x9F\x8E\xB8\xF0\x9F\x8E\xB8","\xFF\xFE bad","\xF0\x9F","\"quote\\\"","<b>&'","tab\there","line\nbreak\r\nX: y","1234","0000","12345678","5,1110,120","5,1110,120,255,Friday band;6,1255,180,95,Sat","20261224,1200,60,0,Xmas","7,1,1","1,60,60","A,B,C","AEST-10","<+1030>-10:30<+11>-11,M10.1.0,M4.1.0","1798027200000","1798027300000","mtx","x32","sched","auto","0123456789abcdef","ABCDEF012345","SIGN-0001","/main/st/mix/fader","MTX:mem_512/60002/0/0/0/0/0","112233445566"};
 int k=R(20); if(k==0)return string(R(300),'A'+R(26)); if(k==1){string s;for(int i=R(70);i--;)s+=(char)R(256);return string(s.c_str());} if(k==2)return std::to_string((int)R(400)-100); return V[R(sizeof V/sizeof*V)]; }
typedef std::map<string,string> A;
string pick(std::initializer_list<const char*> l){return R(9)?string(l.begin()[R(l.size())]):val();}
void shaped(){ sim::Req r; r.host=netMode==NET_STA&&R(2)?"192.168.1.50":"192.168.4.1"; r.method=R(4)?HTTP_GET:HTTP_POST; string lic(86,'A'); static string tick[3]={string(32,'a'),string(32,'b'),string(32,'c')}; 
 auto id=[&]{uint32_t ids[40];int n=listLogs(ids,40);return n&&R(5)?std::to_string(ids[R(n)]):val();}; string sn=pick({"SIGN-1","SIGN-2","SIGN-3"});
 switch(R(24)){ case 0:r.uri="/api/join";r.args=A{{"ssid",pick({"Venue","Caf\xC3\xA9 \"x\"","Gone"})},{"pass",pick({"password1","password1","wrongpass",""})},{"ip",R(3)?"":pick({"192.168.1.60","192.168.4.7"})},{"mask",R(2)?"":pick({"255.255.255.0"})},{"gw",R(2)?"":pick({"192.168.1.1"})},{"display",pick({"0","1"})}};break;
 case 1:r.uri="/api/net";if(R(2))r.args=A{{"setip",pick({"0","1","2"})},{"ip",pick({"","192.168.1.61"})},{"mask",pick({"","255.255.0.0"})},{"gw",pick({"","192.168.1.1"})}};else r.args=A{{pick({"forget","join","finish"}),pick({"0","1","2"})}};break;
 case 2:r.uri="/api/logname";r.args=A{{"id",R(2)?"0":id()},{"name",pick({"","Friday","\xF0\x9F\x8E\xB8 long \xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"})}};break;
 case 3:r.uri="/api/oldlog.csv";r.args=A{{"id",id()}};break; case 4:r.uri="/api/logs";if(!R(4))r.args=A{{"del",id()}};break; case 5:r.uri="/api/log.csv";break; case 6:r.uri="/api/log.json";break; case 7:r.uri=R(2)?"/api/hist":"/api/hist10";break;
 case 8:case 9:r.uri="/api/signinvite";r.method=HTTP_POST;r.args=A{{"sn",sn},{"ticket",R(6)?tick[R(3)]:val()},{"result",pick({"","","","paired","wrong","failed","locked","cancel"})}};break;
 case 10:r.uri="/api/pairscreen";r.method=HTTP_POST;r.args=A{{"id",string(invitations[R(4)].handle.c_str())},{"code",pick({"123456","000000","12345"})}};break;
 case 11:case 12:r.uri=R(2)?"/api/live":"/api/signlive";r.args=A{{"sign",sn},{"v",pick({"2.1.17","2.1.9"})},{"k","0123456789abcdef"},{"pair",pick({"112233445566"})},{"screen","1"}};break;
 case 13:r.uri="/api/removesign";r.method=HTTP_POST;r.args=A{{"sn",sn},{"ip",pick({"192.168.4.2"})}};break; case 14:r.uri="/api/signkey";r.args=A{{"sn",sn},{"ip","192.168.4.2"}};break;
 case 15:r.uri="/api/set";r.args=A{{"plg",pick({"mtx","x32","sq","qu","dlive","qsys","sched"})},{"lic",R(4)?lic:val()}};break; case 16:r.uri="/api/time";r.args=A{{"t",std::to_string(sim::realEpoch+(int64_t)(sim::us-sim::epochAt)/1000+(int)R(600000)-300000)},{"tz","600"},{"tzp",pick({"AEST-10","AEST-10AEDT,M10.1.0,M4.1.0/3","AEST-10AEDT,M12.4.4,M4.1.0/3"})}};break;
 case 17:r.uri="/api/set";r.args=A{{pick({"venSave","venUse","venDel","venOff"}),pick({"0","1","2","3","Bar","Main Hall","Beer Garden","D","E","F","G","H","I"})}};break; case 18:r.uri="/api/set";r.args=A{{"mark",val()}};break; case 19:r.uri="/api/set";r.args=A{{"newlog","1"},{"reset","1"}};break;
 case 20:r.uri="/api/set";r.args=A{{"limOn","1"},{"limDb",pick({"60","70","80","100"})},{"limWin",pick({"0","1","2"})},{"limW",pick({"0","1"})},{"alon",pick({"0","1"})},{"alhold",pick({"0","2"})},{"alback",pick({"0","1"})}};break;
 case 21:r.uri="/api/scan";if(R(2))r.args=A{{"start","1"}};break; case 22:r.uri="/api/displaywifi";r.method=HTTP_POST;r.args=A{{"sync","1"}};break;
 case 23:r.uri="/api/builtin";r.method=HTTP_POST;r.args=A{{"link",productToken},{"k","0123456789abcdef"},{"sn",sn},{"v","2.2.1"},{"job",R(2)?displayJob:val()}};break; }
 if(lockPin.length()&&R(5))r.args["pin"]=lockPin.s; r.hdr["X-PSPL"]="1"; server.q.push_back(r);
 if(signMeter&&R(2)&&productToken[0]){ char m[80]; int n=snprintf(m,80,"%s:R%s%c%s",productToken,displayJob[0]&&R(3)?displayJob:"00000000","CDE"[R(3)],"2.2.1"); if(!R(8))m[R(n)]^=1+R(30); char f[100]; snprintf(f,100,"@%s*%08lx\n",m,(unsigned long)esp_rom_crc32_le(0,(uint8_t*)m,strlen(m))); for(char*c=f;*c;c++)Serial1.in.push_back(*c);
#ifdef POCKETSPL_INTEGRATED
  string q=pick({"INFO","CAL?","CALSTATUS","STOP","DATA 0 e9ff","END"}); if(!R(3))q="CAL94 "+lic; if(!R(3))q="CALSAVE "+lic; if(!R(3))q="BEGIN 9.9.9 150000 "+string(64,'a')+" "+lic; char c9[12];snprintf(c9,12,"*%08lx\n",(unsigned long)esp_rom_crc32_le(0,(uint8_t*)q.data(),q.size())); for(char c:"@!"+q+c9)if(c)Serial1.in.push_back(c);
#endif
 } }
int fuzz(int seed,double secs){
 bool first=sim::nvs.empty(); if(first){ sim::nvs["wired"]=Val{'u',string(1,(char)(seed%3>0))}; if(seed%3==2)sim::nvs["hwModel"]=Val{'u',string(1,2)}; }
 if(seed%3&&first){ sim::nvs["lic_sched"]=Val{'S',string(86,'A')}; sim::nvs["schon"]=Val{'u',string(1,1)}; sim::nvs["sch"]=Val{'S',"3,1200,120,95,Wed;4,1110,60,0,Thu quiet;5,0,1439,255,Fri"}; sim::sigOk=true; sim::ntp=true; sim::nvs["ns0"]=Val{'S',"Venue"}; sim::nvs["np0"]=Val{'S',"password1"}; }
 if(seed%4==0){ static const char*K[]={"sch","venues","tzp","apn","app","pin","latest","alTopic","ns0","removedSigns"}; sim::nvs[K[R(10)]]=Val{'S',string(val())}; }
 sim::us=(uint64_t)R(2)*(4294967296ull-300000)*1000; sim::epochAt=sim::us; WiFi.air={{"Venue","password1",-50},{"Caf\xC3\xA9 \"x\"","",-70},{"\xFF\xFE raw","p",-80},{"",  "",-60}}; WiFi.stations=1; sim::resetReason=1+R(9);
 sim::net=[&](const string&u,const string&){ int k=R(4); return k==0?sim::Net{-1,""}:k==1?sim::Net{404,"no"}:k==2?sim::Net{200,"{\"v\":\"9.9.9\",\"f8\":\"x.bin\",\"s8\":200000,\"h8\":\""+string(64,'a')+"\",\"g8\":\""+string(86,'A')+"\"}"}:sim::Net{200,string(R(6000),'x')}; };
 boot(); uint64_t e=sim::us+(uint64_t)(secs*1e6);
 while(sim::us<e){ int a=R(100); if(!R(40)){sim::sigOk=true;}
  if(a<40)shaped(); else if(a<60){ sim::Req r; r.uri=R(3)?"/api/set":PATHS[R(sizeof PATHS/sizeof*PATHS)]; for(int n=1+R(4);n--;)r.args[KEYS[R(sizeof KEYS/sizeof*KEYS)]]=val(); if(r.args.count("factory")&&R(20))r.args.erase("factory"); if(r.args.count("restart")&&R(20))r.args.erase("restart"); if(lockPin.length()&&R(3))r.args["pin"]=lockPin.s; r.method=R(3)?HTTP_GET:HTTP_POST; if(R(2))r.hdr["X-PSPL"]="1"; if(!R(12))r.hdr["Origin"]="http://evil.example"; if(!R(30))r.host="evil.example";
   if(r.uri=="/api/update"||r.uri=="/api/logo"){ r.method=HTTP_POST; r.file=string(1+R(40000),(char)R(256)); r.abortUpload=!R(3); r.args["size"]=std::to_string(R(2)?r.file.size():R(5000000)); r.args["release"]="9.9.9";r.args["digest"]=string(64,'a');r.args["approval"]=string(86,'A'); if(R(2)&&r.uri=="/api/logo"){int w=1+R(130),h=1+R(130);r.file="PLG1";r.file+=(char)w;r.file+=(char)0;r.file+=(char)h;r.file+=(char)0;r.file+=string(w*h*2,'z');r.abortUpload=false;} }
   server.q.push_back(r); }
  else if(a<68){ static const char*S[]={"help","info","restarts","level","cal94","cal 2.5","cal 99","cal?","factory cal","sn 0007","sn auto","sn \"x","model wired","model battery","lic?","lic mtx x","lic revoke mtx","wifi","scan","wifi reset","nonce","auth AAAA","updating","restarts clear","test","garbage"}; string s=R(5)?S[R(sizeof S/sizeof*S)]:val(); if((s=="test"||s=="wifi reset")&&R(10))s="info"; if(!R(4))s="auth "+string(86,'A'); serial(s); }
  else if(a<76){ sim::pin[PIN_BTN]=1; runFor(R(5)?0.03+R(150)/100.0:0.1); sim::pin[PIN_BTN]=0; }
  else if(a<80)sim::levelDb=R(5)?40+R(75):R(140); else if(a<82)sim::micDead=!sim::micDead&&!R(3); else if(a<84)sim::sigOk=R(2); else if(a<86){sim::gauge=R(6);sim::battV=3.0f+R(130)/100.f;sim::battPct=R(110);sim::battRate=(int)R(60)-30;if(sim::battPct<5&&sim::battV<3.5f)sim::battPct=40;} else if(a<88)WiFi.stations=R(3); else if(a<90){ if(R(2))WiFi.conn=false; else if(WiFi.want.size())WiFi.connAt=sim::us+1000000; } else if(a<91){sim::ntp=R(2);} else if(a<92)sim::fsFail=!R(4); else if(a<94&&R(3)&&wifiOn&&server.up){ get("/api/time",{{"t",std::to_string(sim::realEpoch+(int64_t)(sim::us-sim::epochAt)/1000)},{"tz","600"},{"tzp","AEST-10"}}); }
  runFor(R(10)?R(300)/1000.0:R(20)); if(!R(20))invariants("fuzz"); }
 saveState(); return 0; }
#include "tests.inc"
