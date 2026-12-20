from pathlib import Path
import subprocess,tempfile
m=Path("firmware/PocketSPL/PocketSPL.ino").read_text()
s=Path("firmware/PocketSPL-Sign/PocketSPL-Sign.ino").read_text()
code=r'''
#include <cstdint>
#include <cstring>
#include <string>
#include <cassert>
#include <cstdio>
#include <cmath>
#include <zlib.h>
using std::isfinite;
using String=std::string;
#define SIGN_VERSION "2.1.11"
#define WL_CONNECTED 1
#define SERIAL_8N1 0
#define portENTER_CRITICAL(x)
#define portEXIT_CRITICAL(x)
#define esp_rom_crc32_le crc32
float msqF[]={95};int wMode=0,warmup=0,limDb=100,limGap=4,amberFrom=85,redFrom=90;
bool standby=false,limOn=false,fault=false,autoSignOk=false;
bool micFaulty(){return fault;}
float toDb(float a){return a;}
char productToken[]="abcdef1234567890";
struct {String data; void printf(const char*f,const char*frame,unsigned long crc){char b[220]; snprintf(b,sizeof b,f,frame,crc);data+=b;}
operator bool(){return true;}void end(){}void setRxBufferSize(int){}void begin(int,int,int,int){}
int available(){return data.size();}int read(){int c=data.front();data.erase(0,1);return c;}} Serial1;
uint32_t sampleAtMs=7000,now=7000,lastPaint=0;
uint32_t millis(){return now;}
#define delay(ms) return
int reports=0,updates=0,show=0,held=0,S_NOSIG=2;
bool updating=false,haveLevel=false;
struct {bool on=true; int status(){return on;}} WiFi;
String last,serialNo="SIGN-1";char updKey[17]="1234567890abcdef";
void takeReading(String b){last=b;show=1;}
bool jTrue(String b,String k){return b.find("\""+k+"\":true")!=String::npos;}
void paint(){}

struct AutoRel{String v,file,sha;long size;};
void installApproved(const AutoRel& r){assert(r.v=="2.2.0");updates++;}
int verCmp(String a,String b){return a.compare(b);}
bool autoGet(String,String&){return true;}
AutoRel autoParse(String){return {"2.2.0","sign.bin",String(64,'a'),123456};}
#define AUTO_BASE "https://example.invalid/"
using QueueHandle_t=void*; struct {void println(const char*){}} Serial;
#define portMAX_DELAY 0
#define pdTRUE 1
#define pdPASS 1
#define strlcpy(a,b,n) snprintf(a,n,"%s",b)
void* xQueueCreate(int,size_t){return new String();}
void vQueueDelete(void* p){delete static_cast<String*>(p);}
template<class T>void xQueueOverwrite(void* p,T* v){static_cast<String*>(p)->assign((char*)v,sizeof(T));}
struct Empty{};
template<class T>bool xQueueReceive(void* p,T* v,int){
 auto &buf=*static_cast<String*>(p);
 if(buf.empty()){if(sizeof(T)<100)throw Empty{};return false;}
 assert(buf.size()==sizeof(T));memcpy(v,buf.data(),buf.size());buf.clear();return true;
}
int xTaskCreate(void(*)(void*),const char*,int,void*,int,void*){return 1;}

struct IPAddress {int i;IPAddress(int v):i(v){}String toString(){return std::to_string(i);}};
struct WiFiClient{};
struct HTTPClient{void setReuse(bool){}void setTimeout(int){}void setConnectTimeout(int){}
bool begin(WiFiClient&,String ip,int,String path){return ip=="123" && path=="/api/builtin";}
void addHeader(String,String){}void end(){}
int POST(String b){assert(b.find("link=abcdef1234567890&sn=SIGN-1")==0);reports++;return 200;}};
''' +m[m.index('volatile uint32_t productIP'):m.index('void loop() {',m.index('volatile uint32_t productIP'))]+s[s.index('struct DisplayReport {'):s.index('void loop() {',s.index('struct DisplayReport {'))]+r'''
void worker(){try{reportWorker(nullptr);}catch(Empty&){} }
int main(){
 productIP=123;displayFeed(nullptr);displayLink();worker();assert(show==1 && reports==1 && updates==0);
 WiFi.on=false;autoSignOk=true;
 for(int i=0;i<600;i++){now+=100;sampleAtMs=now;msqF[0]=80+i%20;displayFeed(nullptr);displayLink();assert(show==1 && last.find(std::to_string(80+i%20)+".0")!=String::npos);}
 assert(reports==1 && updates==0);
 String good=last;now+=100;displayFeed(nullptr);Serial1.data[36]^=1;displayLink();assert(last==good);
 now+=650;displayLink();assert(show==S_NOSIG);
 standby=true;displayFeed(nullptr);displayLink();assert(jTrue(last,"standby"));
 WiFi.on=true;standby=false;fault=true;displayFeed(nullptr);displayLink();
 worker();assert(jTrue(last,"fault") && reports==2 && updates==0);
 fault=false;msqF[0]=60;displayFeed(nullptr);displayLink();assert(jTrue(last,"fault"));
 for(int i=0;i<51;i++){now+=100;sampleAtMs=now;displayFeed(nullptr);displayLink();}
 worker();displayLink();assert(updates==1);
 now+=800;displayFeed(nullptr);displayLink();assert(show==S_NOSIG);
 now=UINT32_MAX-50;displayLink();sampleAtMs=now;displayFeed(nullptr);displayLink();
 now+=100;displayLink();assert(show==1);
 now+=651;displayLink();assert(show==S_NOSIG);
 vQueueDelete(reportQueue);vQueueDelete(releaseQueue);
 puts("60 s Wi-Fi outage, frame damage, cable timeout, recovery, fault, standby and update registration passed");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'sim.cpp';p.write_text(code)
 subprocess.run(['c++','-std=c++17','-fsanitize=address,undefined',str(p),'-lz','-o',d+'/sim'],check=True)
 subprocess.run([d+'/sim'],check=True)
