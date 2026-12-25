#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <cmath>
#include <ctime>
#include <cctype>
#include <cstdarg>
#include <string>
#include <map>
#include <vector>
#include <deque>
#include <functional>
#include <memory>
#include <algorithm>
#include <type_traits>
using std::isfinite; using std::isnan;
template<class A,class B> auto min(A a,B b)->typename std::common_type<A,B>::type{return a<b?a:b;}
template<class A,class B> auto max(A a,B b)->typename std::common_type<A,B>::type{return a>b?a:b;}
#define constrain(amt,low,high) ((amt)<(low)?(low):((amt)>(high)?(high):(amt)))
#define PROGMEM
#define radians(d) ((d)*0.017453292519943295)
#define PSTR(x) x
#define F(x) x
#define pgm_read_byte(a) (*(const uint8_t*)(a))
#define pgm_read_word(a) (*(const uint16_t*)(a))
#define pgm_read_dword(a) (*(const uint32_t*)(a))
typedef uint8_t byte; typedef bool boolean;
class __FlashStringHelper;
#include "WStr.h"
extern "C" size_t strlcpy(char*,const char*,size_t);
// ---- time ----
namespace sim {
 extern uint64_t us; extern int crit; void advance(uint64_t);
 struct Restart{const char* why;};
}
static inline uint32_t micros(){sim::us+=1;return (uint32_t)sim::us;}
static inline uint32_t millis(){sim::us+=1;return (uint32_t)(sim::us/1000);}
static inline void delay(uint32_t ms){sim::advance((uint64_t)ms*1000);}
static inline void yield(){}
uint32_t esp_random();
#ifdef PAIR
void pairWait(uint64_t);void pairTask(const char*,void(*)(void*),void*);
#endif
// ---- print ----
class Print{public: virtual ~Print(){} virtual size_t write(uint8_t)=0; virtual size_t write(const uint8_t*b,size_t n){size_t k=0;while(n--)k+=write(*b++);return k;}
 size_t write(const char*b,size_t n){return write((const uint8_t*)b,n);}
 size_t print(const char*s){return write((const uint8_t*)s,strlen(s));} size_t print(const String&s){return print(s.c_str());} size_t print(char c){return write((uint8_t)c);} size_t print(int v){return print(String(v));}
 size_t println(const char*s=""){return print(s)+print("\n");} size_t println(const String&s){return println(s.c_str());}
 __attribute__((format(printf,2,3))) int printf(const char*f,...){char b[4096];va_list a;va_start(a,f);int n=vsnprintf(b,sizeof b,f,a);va_end(a);write((const uint8_t*)b,strlen(b));return n;}
 virtual void flush(){} };
class Stream:public Print{public: virtual int available(){return 0;} virtual int read(){return -1;} size_t readBytes(uint8_t*b,size_t n){size_t k=0;while(k<n){int c=read();if(c<0)break;b[k++]=c;}return k;}};
class StreamString:public Stream,public String{public: size_t write(uint8_t c)override{s+=(char)c;return 1;} size_t write(const uint8_t*b,size_t n)override{s.append((const char*)b,n);return n;}};
#define SERIAL_8N1 0
struct SimSerial:Stream{std::string out;std::deque<uint8_t> in;bool up=true;bool echo=false; void begin(long,int=0,int=0,int=0){} void end(){} void setRxBufferSize(int){} operator bool(){return up;}
 size_t write(uint8_t c)override{out+=(char)c; if(out.size()>400000)out.erase(0,200000); return 1;} int available()override{return in.size();} int read()override{if(in.empty())return -1;int c=in.front();in.pop_front();return c;}};
extern SimSerial Serial,Serial1;
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLDOWN 2
#define INPUT_PULLUP 3
namespace sim{extern int pin[64];}
static inline void pinMode(int,int){} static inline void digitalWrite(int,int){} static inline int digitalRead(int p){return sim::pin[p];}
static inline void setCpuFrequencyMhz(int){} static inline float temperatureRead(){return 41.5f;}
// ---- freertos ----
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
static inline void portENTER_CRITICAL(portMUX_TYPE*){if(sim::crit)abort();sim::crit++;} static inline void portEXIT_CRITICAL(portMUX_TYPE*){sim::crit--;}
#define portMAX_DELAY 0xffffffffu
#define pdMS_TO_TICKS(x) (x)
#define pdPASS 1
#define pdTRUE 1
typedef void* TaskHandle_t; typedef void(*TaskFunction_t)(void*); typedef void* SemaphoreHandle_t;
int xTaskCreate(TaskFunction_t,const char*,int,void*,int,TaskHandle_t*); int xTaskCreatePinnedToCore(TaskFunction_t,const char*,int,void*,int,TaskHandle_t*,int);
static inline void vTaskDelay(uint32_t ms){delay(ms);} static inline void vTaskDelete(void*){}
SemaphoreHandle_t xSemaphoreCreateMutex(); int xSemaphoreTake(SemaphoreHandle_t,uint32_t); int xSemaphoreGive(SemaphoreHandle_t);
// ---- esp ----
typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_TIMEOUT 0x107
#define IRAM_ATTR
#define RTC_NOINIT_ATTR
#define ESP_INTR_FLAG_LEVEL1 2
#define MALLOC_CAP_INTERNAL 1
#define MALLOC_CAP_8BIT 2
static inline size_t heap_caps_get_free_size(int){return 90000;} static inline size_t heap_caps_get_largest_free_block(int){return 60000;}
struct SimESP{uint64_t getEfuseMac(){return 0x665544332211ull;} [[noreturn]] void restart(){throw sim::Restart{"restart"};} uint32_t getFreeHeap(){return 90000;}}; extern SimESP ESP;
enum esp_reset_reason_t{ESP_RST_UNKNOWN,ESP_RST_POWERON,ESP_RST_EXT,ESP_RST_SW,ESP_RST_PANIC,ESP_RST_INT_WDT,ESP_RST_TASK_WDT,ESP_RST_WDT,ESP_RST_DEEPSLEEP,ESP_RST_BROWNOUT,ESP_RST_SDIO,ESP_RST_USB};
namespace sim{extern int resetReason;} static inline esp_reset_reason_t esp_reset_reason(){return (esp_reset_reason_t)sim::resetReason;}
[[noreturn]] static inline void esp_deep_sleep_start(){throw sim::Restart{"off"};}
uint32_t esp_rom_crc32_le(uint32_t,const uint8_t*,uint32_t);
static inline int esp_app_get_elf_sha256(char*b,size_t n){snprintf(b,n,"%s","0123456789abcdef");return 0;}
// core dump
struct esp_core_dump_summary_t{char exc_task[16];uint32_t exc_pc;struct{uint32_t exc_cause;}ex_info;uint8_t app_elf_sha256[17];struct{uint32_t bt[16];uint32_t depth;bool corrupted;}exc_bt_info;};
static inline int esp_core_dump_image_check(){return 1;} static inline int esp_core_dump_get_summary(esp_core_dump_summary_t*){return 1;} static inline int esp_core_dump_get_panic_reason(char*,size_t){return 1;} static inline int esp_core_dump_image_erase(){return 0;}
// partitions / ota
struct esp_partition_t{uint32_t size;uint32_t address;}; enum{ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_COREDUMP,ESP_PARTITION_SUBTYPE_DATA_SPIFFS};
const esp_partition_t* esp_partition_find_first(int,int,const char*); static inline int esp_partition_read(const esp_partition_t*,size_t,void*b,size_t n){memset(b,0xff,n);return 0;}
const esp_partition_t* esp_ota_get_next_update_partition(void*); const esp_partition_t* esp_ota_get_running_partition();
enum esp_ota_img_states_t{ESP_OTA_IMG_VALID,ESP_OTA_IMG_PENDING_VERIFY}; static inline int esp_ota_get_state_partition(const esp_partition_t*,esp_ota_img_states_t*s){*s=ESP_OTA_IMG_VALID;return 0;} static inline int esp_ota_mark_app_valid_cancel_rollback(){return 0;}
// ---- NVS ----
struct Val{char t;std::string b;};
namespace sim{extern std::map<std::string,Val> nvs;extern int nvsWrites;}
struct Preferences{bool begin(const char*,bool){return true;} bool isKey(const char*k){return sim::nvs.count(k);} bool remove(const char*k){sim::nvsWrites++;return sim::nvs.erase(k);}
 void chk(const char*k){if(strlen(k)>15){fprintf(stderr,"NVS key too long: %s\n",k);abort();}}
 template<class T> size_t put(const char*k,char t,T v){chk(k);Val n{t,std::string((char*)&v,sizeof v)};auto i=sim::nvs.find(k);if(i==sim::nvs.end()||i->second.b!=n.b){sim::nvsWrites++;} sim::nvs[k]=n;return sizeof v;}
 template<class T> T get(const char*k,char t,T d){chk(k);auto i=sim::nvs.find(k);if(i==sim::nvs.end())return d;if(i->second.t!=t){fprintf(stderr,"NVS type mismatch %s\n",k);abort();}T v;memcpy(&v,i->second.b.data(),sizeof v);return v;}
#define P(T,n,c) size_t put##n(const char*k,T v){return put<T>(k,c,v);} T get##n(const char*k,T d=0){return get<T>(k,c,d);}
 P(int8_t,Char,'c')P(uint8_t,UChar,'u')P(uint16_t,UShort,'s')P(uint32_t,UInt,'i')P(float,Float,'f')
#undef P
 size_t putBool(const char*k,bool v){return put<uint8_t>(k,'u',v);} bool getBool(const char*k,bool d=false){return get<uint8_t>(k,'u',d);}
 size_t putString(const char*k,const String&v){chk(k);if(v.length()>3999)return 0;auto&x=sim::nvs[k];if(x.b!=v.s)sim::nvsWrites++;x=Val{'S',std::string(v.c_str())};return v.length();}
 String getString(const char*k,const String&d=String()){chk(k);auto i=sim::nvs.find(k);if(i==sim::nvs.end())return d;if(i->second.t!='S'){fprintf(stderr,"NVS type mismatch %s\n",k);abort();}return String(i->second.b);}
 size_t putBytes(const char*k,const void*p,size_t n){chk(k);sim::nvsWrites++;sim::nvs[k]=Val{'B',std::string((const char*)p,n)};return n;} size_t getBytesLength(const char*k){auto i=sim::nvs.find(k);return i==sim::nvs.end()?0:i->second.b.size();}
 size_t getBytes(const char*k,void*p,size_t n){auto i=sim::nvs.find(k);if(i==sim::nvs.end()||i->second.b.size()>n)return 0;memcpy(p,i->second.b.data(),i->second.b.size());return i->second.b.size();}};
typedef std::map<std::string,Val>::iterator* nvs_iterator_t; struct nvs_entry_info_t{char key[16];};
#define NVS_DEFAULT_PART_NAME "nvs"
#define NVS_TYPE_ANY 255
static inline int nvs_entry_find(const char*,const char*,int,nvs_iterator_t*it){if(sim::nvs.empty()){*it=nullptr;return 1;}*it=new std::map<std::string,Val>::iterator(sim::nvs.begin());return 0;}
static inline int nvs_entry_next(nvs_iterator_t*it){if(++**it==sim::nvs.end()){delete *it;*it=nullptr;return 1;}return 0;} static inline int nvs_entry_info(nvs_iterator_t it,nvs_entry_info_t*o){strlcpy(o->key,(*it)->first.c_str(),16);return 0;} static inline void nvs_release_iterator(nvs_iterator_t it){delete it;}
// ---- LittleFS (in memory, 1.5 MB, can lose power or fail at any write) ----
#define FILE_READ "r"
#define FILE_WRITE "w"
namespace sim{extern std::map<std::string,std::string> fs;extern long fsOps,fsCutAt;extern bool fsFail;extern long fsWrites;size_t fsUsed();bool fsOp();}
class File:public Stream{public: struct S{std::string path,data;size_t pos=0;bool w=false,open=true,dir=false,bad=false;std::vector<std::string> list;};std::shared_ptr<S> p; operator bool()const{return p&&p->open;}
 size_t write(uint8_t c)override{return write(&c,1);} size_t write(const uint8_t*b,size_t n)override; int read()override{if(!p||p->pos>=p->data.size())return -1;return (uint8_t)p->data[p->pos++];}
 size_t read(uint8_t*b,size_t n){size_t k=min(n,p->data.size()-p->pos);memcpy(b,p->data.data()+p->pos,k);p->pos+=k;return k;} size_t size()const{return p?p->data.size():0;} int available()override{return p->data.size()-p->pos;}
 void close(); String readString(){String s(p->data.substr(p->pos));p->pos=p->data.size();return s;} const char*name()const{return p->path.c_str()+1;} File openNextFile();};
struct SimFS{bool begin(bool){return true;} bool exists(const String&s){return sim::fs.count(s.s);} bool remove(const String&); bool rename(const String&,const String&); File open(const String&,const char*m="r"); size_t totalBytes(){return 1507328;} size_t usedBytes(){return sim::fsUsed();}}; extern SimFS LittleFS;
// ---- network ----
struct IPAddress{uint32_t v=0;IPAddress(){}IPAddress(uint32_t x):v(x){}IPAddress(int a,int b,int c,int d):v((uint32_t)a|b<<8|c<<16|(uint32_t)d<<24){} operator uint32_t()const{return v;} uint8_t operator[](int i)const{return v>>(8*i);}
 String toString()const{char b[20];snprintf(b,20,"%u.%u.%u.%u",v&255,v>>8&255,v>>16&255,v>>24);return b;} bool fromString(const String&s){unsigned a,b,c,d;char x;if(sscanf(s.c_str(),"%u.%u.%u.%u%c",&a,&b,&c,&d,&x)!=4||a>255||b>255||c>255||d>255)return false;*this=IPAddress(a,b,c,d);return true;}};
#define INADDR_NONE IPAddress(0u)
enum wifi_mode_t{WIFI_OFF,WIFI_STA,WIFI_AP,WIFI_AP_STA}; enum wl_status_t{WL_IDLE_STATUS,WL_CONNECTED=3,WL_DISCONNECTED=6}; enum{WIFI_AUTH_OPEN,WIFI_AUTH_WPA2_PSK=3,WIFI_AUTH_WPA3_PSK=6,WIFI_AUTH_WPA2_WPA3_PSK}; enum{WIFI_SCAN_RUNNING=-1,WIFI_SCAN_FAILED=-2}; enum{WIFI_POWER_15dBm=60}; enum{WIFI_IF_STA,WIFI_IF_AP}; enum{WPA3_SAE_PWE_BOTH=2};
enum{ARDUINO_EVENT_WIFI_AP_STACONNECTED,ARDUINO_EVENT_WIFI_AP_STADISCONNECTED,ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED,ARDUINO_EVENT_WIFI_STA_DISCONNECTED}; typedef int WiFiEvent_t;
struct WiFiEventInfo_t{struct{uint8_t mac[6];}wifi_ap_staconnected;struct{uint8_t mac[6];uint8_t reason;}wifi_ap_stadisconnected;struct{struct{uint32_t addr;}ip;}wifi_ap_staipassigned;struct{uint8_t reason;}wifi_sta_disconnected;};
struct wifi_config_t{struct{int sae_pwe_h2e;struct{bool capable,required;}pmf_cfg;}sta;}; static inline int esp_wifi_get_config(int,wifi_config_t*c){memset(c,0,sizeof*c);return 0;} static inline int esp_wifi_set_config(int,wifi_config_t*){return 0;} int esp_wifi_connect(); static inline int esp_wifi_set_country_code(const char*,bool){return 0;}
struct esp_netif_t; enum{ESP_NETIF_OP_SET,ESP_NETIF_ROUTER_SOLICITATION_ADDRESS,ESP_NETIF_DOMAIN_NAME_SERVER}; static inline esp_netif_t*esp_netif_get_handle_from_ifkey(const char*){return nullptr;} static inline int esp_netif_dhcps_stop(esp_netif_t*){return 0;} static inline int esp_netif_dhcps_start(esp_netif_t*){return 0;} static inline int esp_netif_dhcps_option(esp_netif_t*,int,int,void*,int){return 0;}
struct SimAP{std::string ssid,pass;int rssi;};
struct SimWiFi{std::vector<SimAP> air;int m=0,scanN=WIFI_SCAN_FAILED;uint64_t scanEnd=0;std::string want,pw;bool conn=false,ap=false,autoRe=true;uint64_t connAt=0;int stations=0;std::vector<std::function<void(int,WiFiEventInfo_t)>> ev;std::vector<int> evId;std::string apName;
 bool mode(int x){m=x;if(!(x&1))conn=false;return true;} int getMode(){return m;} int status(){tick();return conn?WL_CONNECTED:WL_DISCONNECTED;} void tick();
 bool softAP(const char*n,const char*p=0,int=0,int=0,int=0){if(strlen(n)>32||(p&&*p&&(strlen(p)<8||strlen(p)>63)))return false;ap=true;apName=n;return true;} void softAPdisconnect(bool){ap=false;} IPAddress softAPIP(){return IPAddress(192,168,4,1);} int softAPgetStationNum(){return ap?stations:0;}
 wl_status_t begin(const char*s,const char*p,int,void*,bool){want=s;pw=p?p:"";conn=false;return WL_DISCONNECTED;} void disconnect(bool=false){conn=false;connAt=0;want="";} void reconnect(){connAt=sim::us+2000000;} void persistent(bool){} void setSleep(bool){} void setTxPower(int){} void setAutoReconnect(bool b){autoRe=b;} void config(IPAddress,IPAddress,IPAddress){} void scanDelete(){scanN=WIFI_SCAN_FAILED;}
 int scanNetworks(bool async=false){if(async){scanN=WIFI_SCAN_RUNNING;scanEnd=sim::us+2500000;return scanN;}delay(2500);return scanN=air.size();} int scanComplete(){if(scanN==WIFI_SCAN_RUNNING&&sim::us>=scanEnd)scanN=air.size();return scanN;}
 String SSID(int i){return i>=0&&i<(int)air.size()?String(air[i].ssid):String();} String SSID(){return conn?String(want):String();} int RSSI(int i){return i<(int)air.size()?air[i].rssi:0;} int channel(int){return 6;} int encryptionType(int i){return air[i].pass.empty()?WIFI_AUTH_OPEN:WIFI_AUTH_WPA2_PSK;} IPAddress localIP(){return conn?IPAddress(192,168,1,50):IPAddress(0u);}
 template<class F> void onEvent(F f,int id){ev.push_back(f);evId.push_back(id);}}; extern SimWiFi WiFi;
struct NetworkClient:Stream{int sock=0;std::string rx;bool connect(const char*,int,int=0){return false;} bool connected(){return false;} void stop(){} size_t write(uint8_t)override{return 1;} size_t write(const uint8_t*,size_t n)override{return n;} IPAddress remoteIP(){return IPAddress(192,168,4,2);}};
struct NetworkClientSecure:NetworkClient{void useBuiltinCACertBundle(){}}; typedef NetworkClient WiFiClient;
struct WiFiUDP{bool begin(int){return true;} int parsePacket(){return 0;} void flush(){} IPAddress remoteIP(){return IPAddress();} int remotePort(){return 0;} bool beginPacket(const char*,int){return true;} size_t write(const uint8_t*,size_t n){return n;} bool endPacket(){return true;} int read(uint8_t*,size_t){return 0;}};
namespace sim{struct Net{int code;std::string body;};extern std::function<Net(const std::string&url,const std::string&post)> net;}
struct HTTPClient{std::string u;sim::Net r{-1,""};struct ST:NetworkClient{std::string d;size_t p=0;int available()override{return d.size()-p;}int read()override{return p<d.size()?(uint8_t)d[p++]:-1;}}st; void setTimeout(int){} void setConnectTimeout(int){} void setReuse(bool){} bool begin(NetworkClient&,const String&x){u=x.s;return true;} void addHeader(const char*,const char*){}
 int GET(){r=sim::net?sim::net(u,""):sim::Net{-1,""};st.d=r.body;st.p=0;return r.code;} int POST(uint8_t*b,size_t n){r=sim::net?sim::net(u,std::string((char*)b,n)):sim::Net{-1,""};return r.code;} int getSize(){return r.body.size();} NetworkClient*getStreamPtr(){return &st;} int writeToStream(Stream*o){return o->write((const uint8_t*)r.body.data(),r.body.size());} void end(){}};
// web server
enum HTTPMethod{HTTP_ANY,HTTP_GET,HTTP_POST,HTTP_OPTIONS}; enum{UPLOAD_FILE_START,UPLOAD_FILE_WRITE,UPLOAD_FILE_END,UPLOAD_FILE_ABORTED}; struct HTTPUpload{int status;size_t currentSize,totalSize;uint8_t buf[1436];}; enum{HC_NONE,HC_WAIT_READ,HC_WAIT_CLOSE};
#define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
namespace sim{struct Req{std::string uri;std::map<std::string,std::string> args,hdr;int method=HTTP_GET;std::string file;bool abortUpload=false;std::string host="192.168.4.1";struct Res*out=nullptr;};struct Res{int code=0;std::string type,body;std::map<std::string,std::string> hdr;int sends=0;size_t want=0;};}
struct WebServer{WebServer(int){} virtual ~WebServer(){} std::deque<sim::Req> q;sim::Req r;sim::Res res,last;bool up=false;HTTPUpload u;struct H{std::string p;int m;std::function<void()> f,uf;};std::vector<H> hs;std::function<void()> nf;int _currentStatus=0;uint32_t _statusChange=0;struct{bool hasClient(){return false;}}_server; void closeClient(){}
 template<class F> void on(const char*p,F f){hs.push_back({p,HTTP_ANY,f,nullptr});} template<class F> void on(const char*p,HTTPMethod m,F f){hs.push_back({p,m,f,nullptr});} template<class F,class G> void on(const char*p,HTTPMethod m,F f,G g){hs.push_back({p,m,f,g});} template<class F> void onNotFound(F f){nf=f;}
 void begin(){up=true;} void stop(){up=false;} void collectHeaders(const char**,int){} bool hasArg(const char*k){return r.args.count(k);} String arg(const char*k){auto i=r.args.find(k);return i==r.args.end()?String():String(i->second);} String header(const char*k){auto i=r.hdr.find(k);return i==r.hdr.end()?String():String(i->second);} String hostHeader(){return String(r.host);} String uri(){return String(r.uri);} int method(){return r.method;} NetworkClient client(){return {};} HTTPUpload&upload(){return u;}
 void sendHeader(const char*k,const String&v){res.hdr[k]=v.s;if(v.s.find_first_of("\r\n")!=std::string::npos){fprintf(stderr,"header injection\n");abort();}} void setContentLength(size_t n){res.want=n;}
 void send(int c,const char*t="",const String&b=String()){if(res.sends++){fprintf(stderr,"two replies to %s\n",r.uri.c_str());abort();}res.code=c;res.type=t;res.body=b.s;} void send_P(int c,const char*t,const char*b){send(c,t,b);} void send_P(int c,const char*t,const char*b,size_t n){send(c,t);res.body.assign(b,n);} void sendContent(const String&s){res.body+=s.s;} void sendContent(const char*b,size_t n){res.body.append(b,n);} void streamFile(File&f,const char*t){send(200,t);res.body=f.p->data;}
 virtual void handleClient();};
struct SimMDNS{bool begin(const char*){return true;} void end(){} void addService(const char*,const char*,int){} void addServiceTxt(const char*,const char*,const char*,const char*){}}; extern SimMDNS MDNS;
enum{ESP_IPADDR_TYPE_V4=0,MDNS_TYPE_PTR=12}; struct mdns_ip_addr_t{struct{int type;union{struct{uint32_t addr;}ip4;}u_addr;}addr;mdns_ip_addr_t*next;}; struct mdns_txt_item_t{const char*key,*value;}; struct mdns_result_t{mdns_result_t*next;char*instance_name,*hostname;mdns_txt_item_t*txt;size_t txt_count;mdns_ip_addr_t*addr;}; struct mdns_search_once_t{};
mdns_search_once_t*mdns_query_async_new(const char*,const char*,const char*,int,int,int,void*); bool mdns_query_async_get_results(mdns_search_once_t*,int,mdns_result_t**,uint8_t*); void mdns_query_async_delete(mdns_search_once_t*); static inline void mdns_query_results_free(mdns_result_t*){} static inline int mdns_service_instance_name_set(const char*,const char*,const char*){return 0;} static inline int mdns_delegate_hostname_add(const char*,mdns_ip_addr_t*){return 0;}
struct SimUpdate{std::string d;size_t want=0;bool run=false;const char* errorString(){return "err";} bool begin(size_t n){d="";want=n;run=true;return true;} size_t write(uint8_t*b,size_t n){if(!run)return 0;d.append((char*)b,n);return n;} bool end(){bool k=run&&d.size()==want;run=false;return k;} void abort(){run=false;} bool isRunning(){return run;}}; extern SimUpdate Update;
void configTime(long,int,const char*,const char*); namespace sim{extern int64_t realEpoch;extern bool ntp;} time_t simTime(time_t*);
// ---- buses ----
struct SimWire:Stream{int a=0,reg=0;std::deque<uint8_t> rx;void begin(){} void beginTransmission(int x){a=x;first=true;} bool first=true;size_t write(uint8_t c)override{if(first){reg=c;first=false;}return 1;} int endTransmission(bool=true); int requestFrom(uint8_t,uint8_t); int read()override{if(rx.empty())return -1;int c=rx.front();rx.pop_front();return c;}}; extern SimWire Wire; namespace sim{extern bool gauge;extern float battV,battPct,battRate;}
struct SPIClass{void begin(int,int,int,int){}}; extern SPIClass SPI;
typedef int i2s_mode_t;enum{I2S_MODE_MASTER=1,I2S_MODE_RX=8};enum{I2S_BITS_PER_SAMPLE_32BIT=32};enum{I2S_CHANNEL_FMT_ONLY_LEFT=4};enum{I2S_COMM_FORMAT_STAND_I2S=1};enum{I2S_PIN_NO_CHANGE=-1};enum i2s_port_t{I2S_NUM_0};
struct i2s_config_t{i2s_mode_t mode;int sample_rate,bits_per_sample,channel_format,communication_format,intr_alloc_flags,dma_buf_count,dma_buf_len;bool use_apll;};struct i2s_pin_config_t{int mck_io_num,bck_io_num,ws_io_num,data_out_num,data_in_num;};
static inline int i2s_driver_install(i2s_port_t,i2s_config_t*,int,void*){return 0;} static inline int i2s_set_pin(i2s_port_t,i2s_pin_config_t*){return 0;} static inline int i2s_driver_uninstall(i2s_port_t){return 0;} static inline int i2s_zero_dma_buffer(i2s_port_t){return 0;} int i2s_read(i2s_port_t,void*,size_t,size_t*,uint32_t);
// ---- crypto: a "signature" is right when the test says so ----
namespace sim{extern bool sigOk;}
struct mbedtls_ecp_group{};struct mbedtls_ecp_point{};struct mbedtls_mpi{};enum{MBEDTLS_ECP_DP_SECP256R1}; static inline void mbedtls_ecp_group_init(void*){} static inline void mbedtls_ecp_point_init(void*){} static inline void mbedtls_mpi_init(void*){} static inline void mbedtls_ecp_group_free(void*){} static inline void mbedtls_ecp_point_free(void*){} static inline void mbedtls_mpi_free(void*){} static inline int mbedtls_ecp_group_load(void*,int){return 0;} static inline int mbedtls_mpi_read_binary(void*,const uint8_t*,int){return 0;} static inline int mbedtls_ecp_point_read_binary(void*,void*,const uint8_t*,int){return 0;} static inline int mbedtls_ecdsa_verify(void*,const uint8_t*,int,void*,void*,void*){return sim::sigOk?0:1;}
struct mbedtls_sha256_context{uint32_t c;}; static inline void mbedtls_sha256_init(mbedtls_sha256_context*){} static inline void mbedtls_sha256_free(mbedtls_sha256_context*){} static inline int mbedtls_sha256_starts(mbedtls_sha256_context*x,int){x->c=0;return 0;} static inline int mbedtls_sha256_update(mbedtls_sha256_context*x,const uint8_t*b,size_t n){x->c=esp_rom_crc32_le(x->c,b,n);return 0;} static inline int mbedtls_sha256_finish(mbedtls_sha256_context*x,uint8_t*o){memset(o,0,32);memcpy(o,&x->c,4);return 0;} static inline int mbedtls_sha256(const uint8_t*,size_t,uint8_t*o,int){memset(o,0,32);return 0;}

#define time(x) simTime(x)
