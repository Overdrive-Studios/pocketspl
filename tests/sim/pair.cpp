// The real meter program and the real sign program running side by side: a PS-1S (joined by its cable) or a meter and a
// stage sign (venue WiFi). Each runs in its own fiber on one shared clock, so either can block while the other carries on.
#define PAIR
#include "drive.cpp"
#undef PS_METER
#undef PS_CAL
#include <ucontext.h>
#include "same.inc"          // functions both programs have: the sign's get their own names
// ---------- fibers ----------
struct Fiber{const char*name;std::function<void()> go;ucontext_t c;std::vector<char> st;uint64_t wake=0;bool dead=false;string why;int dev;};
static std::vector<Fiber*> fib; static Fiber*cur=nullptr; static ucontext_t home;
static void trampoline(){Fiber*f=cur;try{f->go();f->why="returned";}catch(sim::Restart&r){f->why=r.why;}f->dead=true;swapcontext(&f->c,&home);}
Fiber*spawn(const char*n,int dev,std::function<void()> g){auto*f=new Fiber;f->name=n;f->dev=dev;f->go=g;f->st.resize(8<<20);getcontext(&f->c);f->c.uc_stack.ss_sp=f->st.data();f->c.uc_stack.ss_size=f->st.size();f->c.uc_link=&home;makecontext(&f->c,trampoline,0);f->wake=sim::us;fib.push_back(f);return f;}
void pairWait(uint64_t d){if(!cur){sim::pass(d);return;}if(sim::crit){fprintf(stderr,"waited inside a lock\n");abort();}cur->wake=sim::us+d;Fiber*f=cur;swapcontext(&f->c,&home);}
void pairTask(const char*n,void(*f)(void*),void*a){spawn(n,cur?cur->dev:0,[=]{f(a);});}
// ---------- the sign ----------
static std::map<string,Val> signNvs; static int signPin[64]; static void(*signIsr)()=nullptr;
struct Swap{Swap(){std::swap(sim::nvs,signNvs);}~Swap(){std::swap(sim::nvs,signNvs);}};
static uint16_t panelPx[2048]; static bool cableOn=true; static int noise1=0;           // noise1: one character in N is damaged
static std::vector<std::pair<IPAddress,bool>> onAir;       // web servers announced on the network, and whether they're PocketSPL
static bool meterReachable=true;
#undef ESP
namespace sgn{
 struct Preferences{::Preferences p;
#define W(R,N,A,C) R N A{Swap s;return p.N C;}
  bool begin(const char*,bool){return true;} W(bool,isKey,(const char*k),(k)) W(bool,remove,(const char*k),(k)) W(size_t,putString,(const char*k,const String&v),(k,v)) W(String,getString,(const char*k,const String&d=String()),(k,d)) W(size_t,putBool,(const char*k,bool v),(k,v)) W(bool,getBool,(const char*k,bool d=false),(k,d)) W(size_t,putUChar,(const char*k,uint8_t v),(k,v)) W(uint8_t,getUChar,(const char*k,uint8_t d=0),(k,d)) W(size_t,putBytes,(const char*k,const void*b,size_t n),(k,b,n)) W(size_t,getBytesLength,(const char*k),(k)) W(size_t,getBytes,(const char*k,void*b,size_t n),(k,b,n))
#undef W
 };
 struct E2:SimESP{uint64_t getEfuseMac(){return 0x0a0b0c332211ull;}} ESP;
 SimSerial Serial,Serial1; SimUpdate Update;
 static int digitalRead(int p){return signPin[p];}
 struct W2:SimWiFi{ std::string host; IPAddress me{192,168,1,51};
  int status(){if(connAt&&sim::us>=connAt){connAt=0;for(auto&a:air)if(a.ssid==want&&a.pass==pw)conn=true;}return conn?WL_CONNECTED:WL_DISCONNECTED;}
  void begin(const char*s,const char*p=nullptr){want=s;pw=p?p:"";conn=false;connAt=sim::us+1800000;begins++;} int begins=0;
  void disconnect(bool=false,bool=false){conn=false;connAt=0;} void setHostname(const char*h){host=h;} IPAddress localIP(){return conn?me:IPAddress(0u);} IPAddress gatewayIP(){return want.rfind("PocketSPL",0)==0?IPAddress(192,168,4,1):IPAddress(192,168,1,1);} bool softAP(const char*n){return SimWiFi::softAP(n);} } WiFi;
 struct M2{bool begin(const char*){return true;}void end(){} IPAddress queryHost(const String&,int){delay(300);return IPAddress(0u);} int queryService(const char*,const char*){delay(2000);return WiFi.conn?onAir.size():0;} String txt(int i,const char*){return onAir[i].second?"PS-1":"";} IPAddress address(int i){return onAir[i].first;}} MDNS;
 static sim::Res ask(const string&host,const string&uri,bool post,const string&body,uint32_t limitMs){
  sim::Res none;none.code=-1; if(!WiFi.conn||!meterReachable){delay(limitMs);return none;} bool sta=::WiFi.conn&&host=="192.168.1.50",ap=::WiFi.ap&&host=="192.168.4.1"; if(!sta&&!ap||!server.up){delay(limitMs);return none;}
  sim::Req q;size_t k=uri.find('?');q.uri=uri.substr(0,k);string a=k==string::npos?"":uri.substr(k+1);if(post)a=body;q.method=post?HTTP_POST:HTTP_GET;q.host=host;
  for(size_t i=0;i<a.size();){size_t e=a.find('&',i);if(e==string::npos)e=a.size();string kv=a.substr(i,e-i);size_t m=kv.find('=');if(m!=string::npos)q.args[kv.substr(0,m)]=kv.substr(m+1);i=e+1;}
  auto*r=new sim::Res;q.out=r;server.q.push_back(q);uint64_t t=sim::us; while(!r->code&&sim::us-t<limitMs*1000ull)delay(1); if(!r->code)return none; sim::Res x=*r;delete r;return x;}
 struct HTTPClient{sim::Res r;string h,u;uint32_t lim=1000;struct ST:NetworkClient{string d;size_t p=0;int available()override{return min<size_t>(d.size()-p,1400);}int read()override{return p<d.size()?(uint8_t)d[p++]:-1;}}st;
  void setTimeout(int t){lim=t;}void setConnectTimeout(int){}void setReuse(bool){}void addHeader(const char*,const char*){}void end(){}
  bool begin(NetworkClient&,const String&host,int,const String&path){h=host.s;u=path.s;return true;} bool begin(NetworkClient&,const String&url){h="";u=url.s;return true;}
  int run(bool p,const string&b){if(h.size())r=ask(h,u,p,b,lim);else{delay(150);auto n=WiFi.conn&&sim::net?sim::net(u,b):sim::Net{-1,""};r=sim::Res{};r.code=n.code;r.body=n.body;}st.d=r.body;st.p=0;return r.code;}
  int GET(){return run(false,"");} int POST(const String&b){return run(true,b.s);} int getSize(){return r.body.size();} NetworkClient*getStreamPtr(){return &st;} int writeToStream(Stream*o){int n=o->write((const uint8_t*)r.body.data(),r.body.size());return n;}};
 struct Q{size_t n;bool full=false;std::vector<char> d;};typedef Q*QueueHandle_t; static Q*xQueueCreate(int,size_t n){auto*q=new Q;q->n=n;q->d.resize(n);return q;} static void vQueueDelete(Q*q){delete q;} static void xQueueOverwrite(Q*q,const void*p){memcpy(q->d.data(),p,q->n);q->full=true;}
 static int xQueueReceive(Q*q,void*p,uint32_t w){while(!q->full){if(!w)return 0;delay(5);}memcpy(p,q->d.data(),q->n);q->full=false;return 1;}
 static int xTaskCreate(TaskFunction_t f,const char*n,int,void*a,int,void*){spawn(n,1,[=]{f(a);});return 1;}
 struct DNSServer{void start(int,const char*,IPAddress){}void processNextRequest(){}};
 static void attachInterrupt(int,void(*f)(),int){signIsr=f;}
#define ARDUINO_ISR_ATTR
#define CHANGE 3
#define PROTOMATTER_OK 0
 struct Adafruit_Protomatter:GFXcanvas16{int f=0;Adafruit_Protomatter(int w,int,int,uint8_t*,int a,uint8_t*,int,int,int,bool):GFXcanvas16(w,2<<a){} int begin(){return 0;} void show(){memcpy(panelPx,getBuffer(),sizeof panelPx);} uint32_t getFrameCount(){return 0;} static uint16_t color565(uint8_t r,uint8_t g,uint8_t b){return (r&0xF8)<<8|(g&0xFC)<<3|b>>3;}};
struct AutoRel; void installApproved(const AutoRel&);
#include "sgn/sign.cpp"
}
static const char*SHOW[]={"start","wifi","find","level","nosignal","fault","standby","pair"};
static Fiber*fm,*fs; static long cutBytes=0;
static void pump(){ auto&a=::Serial1.out;if(a.size()){if(cableOn&&fs&&!fs->dead)for(char c:a){if(noise1&&!R(noise1))c^=1<<R(7);sgn::Serial1.in.push_back(c);}a.clear();} auto&b=sgn::Serial1.out;if(b.size()){if(cableOn&&!fm->dead)for(char c:b){if(noise1&&!R(noise1))c^=1<<R(7);::Serial1.in.push_back(c);}b.clear();}
 while(sgn::Serial1.in.size()>1024)sgn::Serial1.in.pop_front(); while(::Serial1.in.size()>1024)::Serial1.in.pop_front(); }
static std::function<void()> watch;
void run(double s){ uint64_t end=sim::us+(uint64_t)(s*1e6); for(;;){ pump(); Fiber*n=nullptr; for(auto*f:fib)if(!f->dead&&(!n||f->wake<n->wake))n=f; if(!n||n->wake>=end){if(end>sim::us)sim::pass(end-sim::us);break;} if(n->wake>sim::us)sim::pass(n->wake-sim::us); cur=n;swapcontext(&home,&n->c);cur=nullptr; if(n->dead)for(auto*f:fib)if(f->dev==n->dev)f->dead=true; if(watch)watch(); } }
sim::Res phone(const string&u,A a={},int m=HTTP_GET){sim::Req q;q.uri=u;q.args=a;q.method=m;q.hdr["X-PSPL"]="1";sim::Res r;q.out=&r;server.q.push_back(q);for(int i=0;i<4000&&!r.code&&!fm->dead;i++)run(.005);return r;}
sim::Res toSign(const string&u,A a={},int m=HTTP_GET,const string&file="",bool cut=false){sim::Req q;q.uri=u;q.args=a;q.method=m;q.file=file;q.abortUpload=cut;auto*r=new sim::Res;q.out=r;sgn::web.q.push_back(q);for(int i=0;i<4000&&!r->code&&!fs->dead;i++)run(.005);return r->code?*r:sgn::web.res;}
void press(int pin,double s){signPin[pin]=0;if(pin==6&&signIsr)signIsr();run(s);signPin[pin]=1;if(pin==6&&signIsr)signIsr();run(.1);}
string usb(const string&s,double wait=1){sgn::Serial.out.clear();for(char c:s+"\n")sgn::Serial.in.push_back(c);run(wait);return sgn::Serial.out;}
string bridge(const string&q){sgn::Serial.out.clear();for(char c:q+"\n")sgn::Serial.in.push_back(c);for(int i=0;i<1200;i++){run(.005);size_t a=sgn::Serial.out.find(string("!")+q[2]+" ");if(a!=string::npos&&sgn::Serial.out.find('\n',a)!=string::npos)return sgn::Serial.out.substr(a+3,sgn::Serial.out.find('\n',a)-a-3);}return "(silence)";}
void panel(const char*f){std::ofstream o(string("shots/")+f+".ppm",std::ios::binary);const int Z=8;o<<"P6 "<<64*Z<<" "<<32*Z<<" 255\n";auto*b=panelPx;for(int y=0;y<32*Z;y++)for(int x=0;x<64*Z;x++){uint16_t c=b?b[2047-((y/Z)*64+x/Z)]:0;if(y%Z==0||x%Z==0)c=0;char p[3]={(char)((c>>11)*255/31),(char)((c>>5&63)*255/63),(char)((c&31)*255/31)};o.write(p,3);}}
int lit(){auto*b=panelPx;int n=0;for(int i=0;i<2048;i++)n+=b[i]!=0;return n;}
#define ON(s) (sgn::show==sgn::s)
#define IS(s) CHECK(ON(s),"sign shows %s, line %d",SHOW[sgn::show],__LINE__)
void shows(double want,int colour,int line){CHECK(ON(S_LEVEL)&&sgn::haveLevel&&fabs(sgn::displayDb-want)<0.6&&sgn::held==colour,"line %d: sign %s %.2f colour %d, wanted %.1f colour %d",line,SHOW[sgn::show],sgn::displayDb,sgn::held,want,colour);}
#define SHOWS(w,c) shows(w,c,__LINE__)
void power(bool sign=true){ sim::kind=1;   // a 1 kHz tone: the number played is the number shown
 std::normal_distribution<float> g; std::mt19937 r2(5); for(float&x:sim::noise)x=g(r2); double e=0;for(float x:sim::noise)e+=x*x; for(float&x:sim::noise)x/=sqrt(e/4096); for(int&p:signPin)p=1; fm=spawn("meter",0,[]{setup();for(;;){loop();if(sim::us==cur->wake)delay(1);}}); fs=sign?spawn("sign",1,[]{sgn::setup();for(;;)sgn::loop();}):nullptr; }
int ps1s(); int stage(); int pairfuzz(int,double);
int main(int c,char**v){string m=v[1];int seed=c>2?atoi(v[2]):1;rng.seed(seed);int r=0; sim::nvs["wifi"]=Val{'u',string(1,1)};
 r=m=="ps1s"?ps1s():m=="stage"?stage():pairfuzz(seed,c>3?atof(v[3]):300);
 printf("%s seed %d: %d checks ok, %d wrong, %ld requests, %.0f s simulated%s%s\n",m.c_str(),seed,good,bad,reqs,sim::us/1e6,fm->dead?", meter restarted: ":"",fm->dead?fm->why.c_str():"");return r||bad?1:0;}
#include "pair.inc"
