// macOS host harness. Use real SHA-256, mock flash, UART and approval result.
#ifdef __APPLE__
#include <CommonCrypto/CommonDigest.h>
#else
#include <openssl/sha.h>               // Linux (CI): same SHA-256 calls under OpenSSL's names
#define CC_SHA256_CTX SHA256_CTX
#define CC_SHA256_Init SHA256_Init
static int CC_SHA256_Update(SHA256_CTX* c,const void* d,size_t n){return SHA256_Update(c,d,n);}
#define CC_SHA256_Final SHA256_Final
static unsigned char* CC_SHA256(const void* d,size_t n,unsigned char* md){return SHA256((const unsigned char*)d,n,md);}
#endif
#include <cassert>
#include <cmath>
#include <string>
#include <cstdio>
#include <iostream>
#include <zlib.h>
using namespace std;
struct String: string{
 using string::string;
 String(float f,int):string(to_string(f).substr(0,to_string(f).find('.')+3)){}
 String(const string& s):string(s){}
 String(unsigned n):string(to_string(n)){}
 String(int n):string(to_string(n)){}
 String substring(int i,int j=-1)const{return substr(i,j<0?npos:j-i);}
 int indexOf(char c,int i)const{return (int)find(c,i);}
 bool startsWith(const string&s)const{return find(s)==0;}
 void remove(int i,int n){erase(i,n);}
};
String operator+(const String&a,unsigned n){return string(a)+to_string(n);}
String operator+(const string&a,unsigned n){return a+to_string(n);}
uint32_t nowMs=1;
unsigned millis(){return nowMs;}
void delay(int ms){nowMs+=ms;}
struct Flash {
 bool open=false;unsigned writes=0,commits=0,size=3300000;bool bad=false;
 bool begin(unsigned){open=true;writes=0;return true;}
 bool isRunning(){return open;}
 unsigned write(uint8_t*,unsigned n){if(bad)return 0;writes+=n;return n;}
 void abort(){open=false;}
 bool end(){open=false;commits++;return true;}
}Update;
Flash* esp_ota_get_next_update_partition(void*){return &Update;}
struct Port{
 operator bool(){return true;} int available(){return 0;}int read(){return -1;}
 void flush(){} void restart(){}
 void printf(const char*,...){}
}Serial1,Serial,ESP;
#define mbedtls_sha256_context CC_SHA256_CTX
#define mbedtls_sha256_init(c) ((void)0)
#define mbedtls_sha256_free(c) ((void)0)
#define mbedtls_sha256_starts(c,b) (!CC_SHA256_Init(c))
#define mbedtls_sha256_update(c,b,n) (!CC_SHA256_Update(c,b,n))
#define mbedtls_sha256_finish(c,d) (!CC_SHA256_Final(d,c))
#define esp_rom_crc32_le crc32
#define FW_VERSION "2.1.9"
#define SIGN_VERSION "2.1.14"
bool signedBy(const String&,const String& proof){return proof==string(86,'X');}
int verCmp(const String&a,const String&b){return a.compare(b);}
void updateTried(const String&){}
#ifdef PS_METER
#define PS_CAL
unsigned esp_random(){return ++nowMs;}
String licenceId(){return "ABCDEF123456";}
bool usbReady,usbMeasuring,factoryCalSet;
float calOffset,usbOffset,factoryCal;
void startCal94(){usbReady=false;}
struct Settings{
 float saved=0;bool fail=false,ok=false;
 float getFloat(const String& k,float){return k=="cal"?calOffset:saved;}
 unsigned putFloat(const String&,float x){if(fail)return 0;saved=x;return 4;}
 unsigned putBool(const String&,bool v){ok=v;return 1;}
 bool getBool(const String&,bool){return ok;}
}prefs;
#endif
#include "service.h"
String hexOf(const string&s){
 string r;char h[3];for(unsigned char c:s){snprintf(h,3,"%02x",c);r+=h;}return r;
}
int main(){
 using namespace Service;
#ifdef PS_METER
 const String beginCal="CAL94 "+string(86,'X'),saveCal="CALSAVE "+string(86,'X');
 assert(handle(saveCal,false)=="EXPIRED");
 assert(handle("CAL?",true)=="BUSY");
 for(int scenario=0;scenario<5;scenario++){
   assert(handle("CAL?",false).startsWith("KEY ABCDEF123456 "));
   assert(handle("CAL94 "+string(86,'Z'),false)=="REFUSED");
   assert(handle(beginCal,false)=="STARTED");
   assert(handle("CALSTATUS",true)=="WAIT");
   assert(handle(saveCal,true)=="BUSY");
   usbMeasuring=false;usbReady=scenario!=0;usbOffset=calOffset=1.25f;
   assert(handle("CALSTATUS",false)==(scenario?"OFFSET 1.25":"FAILED"));
   if(scenario==1)nowMs+=120001;
   if(scenario==2)calOffset=2;
   prefs.fail=scenario==3;
   assert(handle(saveCal,false)==(scenario==4?"SAVED 1.25":scenario==3?"STORAGE":scenario==1?"EXPIRED":"FAILED"));
   assert(factoryCalSet==(scenario==4));
   assert(handle(saveCal,false)=="EXPIRED");
 }
 assert(factoryCal==1.25f && prefs.ok);
#endif
 string payload(100000,'x');payload[0]=0xe9;
 string marker=string(id).substr(0,11)+"2.2.0;";
 payload.replace(188,marker.length(),marker);
 auto begin=[&](){unsigned char d[32];CC_SHA256(payload.data(),payload.size(),d);return String("BEGIN 2.2.0 100000 "+hexOf(string((char*)d,32))+" "+string(86,'X'));};
 auto run=[](String q){return handle(q,false);};
 auto data=[&](unsigned i){return "DATA "+to_string(i)+" "+hexOf(payload.substr(i,192));};
 auto stream=[&](){for(unsigned i=0;i<payload.size();i+=192)assert(run(data(i))=="NEXT "+to_string(min(i+192,100000u)));};
 assert(handle(begin(),true)=="BUSY");
 auto bad=begin();bad.back()='Y';assert(run(bad)=="APPROVAL"&&!active);
 auto old=begin();old.replace(6,5,"1.0.0");assert(run(old)=="VERSION");
 assert(run(begin())=="NEXT 0");assert(run(data(192))=="NEXT 0");
 assert(run(data(0))=="NEXT 192");assert(run(data(0))=="NEXT 192");assert(Update.writes==192);
 assert(run("END")=="ERROR"&&!active);
 run(begin());nowMs+=15001;assert(!busy()&&!Update.open);
 run(begin());Update.bad=true;assert(run(data(0))=="ERROR");Update.bad=false;
 run(begin());payload[999]='z';stream();assert(run("END")=="ERROR");
 payload[188]='Q';run(begin());stream();assert(run("END")=="ERROR"&&!Update.commits);
 payload[188]='P';run(begin());stream();assert(run("END")=="INSTALLED"&&Update.commits==1);
 String frame="INFO*00000000";assert(!unpack(frame));
 cout<<id<<" transfer and negative tests passed"<<endl;
}
