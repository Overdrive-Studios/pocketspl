#pragma once
#include <Update.h>
#include <mbedtls/sha256.h>
#include <esp_rom_crc.h>
#include <esp_ota_ops.h>
bool signedBy(const String&,const String&);
int verCmp(const String&,const String&);
void updateTried(const String&);
namespace Service {
#ifdef PS_METER
extern const char id[] = "PS1S-USB-M/" FW_VERSION ";";
#else
extern const char id[] = "PS1S-USB-S/" SIGN_VERSION ";";
#endif
static uint32_t at,received,total;
static bool active;
static String hash,version,expected;
static unsigned matched;
static bool tagged;
static mbedtls_sha256_context sha;
static uint8_t buf[192];
static int digit(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
static bool number(const String& s,uint32_t& v){
 if(!s.length()||s.length()>7)return false;
 v=0;for(char c:s){if(c<'0'||c>'9')return false;v=v*10+c-'0';}return true;
}
static void stop(){
 if(active){Update.abort();mbedtls_sha256_free(&sha);active=false;}
}
static bool busy(){if(active && millis()-at>15000)stop();return active;}
static String fail(){stop();return "ERROR";}
#ifdef PS_CAL
// One short-lived challenge per measurement. Never grant a general admin session.
static String calibration(const String& q,bool locked){
 static String token;
 static uint32_t issued;
 static bool started;
 if(active || Update.isRunning())return "BUSY";
 if(q=="CAL?"){
   if(locked)return "BUSY";
   char nonce[17];
   snprintf(nonce,sizeof nonce,"%08lx%08lx",(unsigned long)esp_random(),(unsigned long)esp_random());
   token=licenceId()+" "+nonce;
   issued=millis();started=false;
   return "KEY "+token;
 }
 if(!token.length() || millis()-issued>120000){token="";return "EXPIRED";}
 if(q=="CALSTATUS" && started){
   if(usbMeasuring)return "WAIT";
   if(!usbReady || usbOffset!=calOffset)return "FAILED";
   return "OFFSET "+String(usbOffset,2);
 }
 if(locked)return "BUSY";
 String action=started?"CALSAVE":"CAL94";
 if(!q.startsWith(action+" ") || q.length()!=action.length()+87 ||
    !signedBy("PocketSPL|PS1S|"+action+"|"+token,q.substring(action.length()+1)))return "REFUSED";
 if(!started){
   startCal94();usbMeasuring=started=true;
   return "STARTED";
 }
 token="";
 if(!usbReady || usbOffset!=calOffset || prefs.getFloat("cal",NAN)!=usbOffset)return "FAILED";
 usbReady=false;
 if(prefs.putFloat("fcal",usbOffset)!=sizeof(float) || prefs.getFloat("fcal",NAN)!=usbOffset ||
    (!factoryCalSet && prefs.putBool("fcalok",true)!=1) || !prefs.getBool("fcalok",false))return "STORAGE";
 factoryCal=usbOffset;factoryCalSet=true;
 return "SAVED "+String(factoryCal,2);
}
#endif
static String handle(String q,bool locked){
 busy();
#ifdef PS_CAL
 if(q.startsWith("CAL"))return calibration(q,locked);
#endif
 if(q=="INFO")return String(id);
 if(q=="STOP"){stop();return "STOPPED";}
 if(q.startsWith("BEGIN ")){
  if(active||locked||Update.isRunning())return "BUSY";
  int i=q.indexOf(' ',6),j=q.indexOf(' ',i+1),k=q.indexOf(' ',j+1);
  if(i<7||i>17||j<=i||k!=j+65||q.length()!=k+87)return "FORMAT";
  version=q.substring(6,i);hash=q.substring(j+1,k);
  if(!number(q.substring(i+1,j),total)||total<100000)return "SIZE";
  auto part=esp_ota_get_next_update_partition(nullptr);
  if(!part||total>part->size)return "SIZE";
  for(char c:hash)if(digit(c)<0)return "FORMAT";
  unsigned a,b,c;char extra;
  if(sscanf(version.c_str(),"%3u.%3u.%3u%c",&a,&b,&c,&extra)!=3||version!=String(a)+"."+b+"."+c)return "VERSION";
#ifdef PS_METER
  String msg=String("PocketSPL|FW|")+version+"|8MB|";
  if(verCmp(version,FW_VERSION)<=0)return "VERSION";
#else
  String msg=String("PocketSPL|SIGN|")+version+"|";
  if(verCmp(version,SIGN_VERSION)<=0)return "VERSION";
#endif
  if(!signedBy(msg+total+"|"+hash,q.substring(k+1)))return "APPROVAL";
  expected=String(id).substring(0,11)+version+";";
  matched=0;tagged=false;
  if(!Update.begin(total))return "SPACE";
  active=true;received=0;at=millis();mbedtls_sha256_init(&sha);
  if(mbedtls_sha256_starts(&sha,0))return fail();
  return "NEXT 0";
 }
 if(!active)return "IDLE";
 if(q.startsWith("DATA ")){
  int i=q.indexOf(' ',5);uint32_t pos;
  if(i<6||!number(q.substring(5,i),pos))return fail();
  unsigned len=q.length()-i-1;
  if(!len||len%2||len>sizeof(buf)*2)return fail();
  if(pos!=received)return String("NEXT ")+received;
  if(len/2>total-received)return fail();
  for(unsigned n=0;n<len;n+=2){
   int x=digit(q[i+1+n]),y=digit(q[i+2+n]);if(x<0||y<0)return fail();
   buf[n/2]=x*16+y;
  }
  if(!received&&buf[0]!=0xe9)return fail();
  for(unsigned i=0;i<len/2&&!tagged;i++){
   if(buf[i]==expected[matched])matched++;
   else matched=buf[i]==expected[0]?1:0;
   if(matched==expected.length())tagged=true;
  }
  if(mbedtls_sha256_update(&sha,buf,len/2)||Update.write(buf,len/2)!=len/2)return fail();
  at=millis();received+=len/2;return String("NEXT ")+received;
 }
 if(q=="END"&&received==total&&tagged){
  uint8_t digest[32];if(mbedtls_sha256_finish(&sha,digest))return fail();
  for(int i=0;i<32;i++)if(digest[i]!=16*digit(hash[2*i])+digit(hash[2*i+1]))return fail();
  if(!Update.end())return fail();
  updateTried(version);
  mbedtls_sha256_free(&sha);active=false;return "INSTALLED";
 }
 return fail();
}
static uint32_t crc(const String& s){return esp_rom_crc32_le(0,(const uint8_t*)s.c_str(),s.length());}
static void send(const String& s){Serial1.printf("@!%s*%08lx\n",s.c_str(),(unsigned long)crc(s));}
static bool unpack(String& q){
 int n=q.length()-9;if(n<2||q[n]!='*')return false;
 String data=q.substring(0,n);char check[9];snprintf(check,9,"%08lx",(unsigned long)crc(data));
 if(q.substring(n+1)!=check)return false;
 q=data;return true;
}
#ifdef PS_METER
static void incoming(String q,bool locked){
 if(!unpack(q))return;
 String r=handle(q,locked);send(r);
 if(r=="INSTALLED"){Serial1.flush();delay(200);ESP.restart();}
}
#else
static uint32_t lastRemote;
static bool remote;
static bool reserved(){if(remote&&millis()-lastRemote>17000)remote=false;return busy()||remote;}
static String bridge(const String& q){
 if(busy()||!Serial1)return "BUSY";
 while(Serial1.available())Serial1.read();
 send(q);
 String result;bool reading=false;uint32_t start=millis();
 while(millis()-start<4500){
  if(!Serial1.available()){delay(1);continue;}
  int c=Serial1.read();
  if(c=='@'){result="";reading=true;continue;}
  if(!reading)continue;
  if(c=='\n'){
   if(result.startsWith("!")){
    result.remove(0,1);
    if(unpack(result)){
     if(result.startsWith("NEXT ")){remote=true;lastRemote=millis();}
     if(result=="INSTALLED"||result=="STOPPED"||result=="IDLE")remote=false;
     return result;
    }
   }
   reading=false;
  }else if(result.length()<80)result+=(char)c;else reading=false;
 }
 return "TIMEOUT";
}
static void usb(const String& s,bool enabled){
 String r="MODEL";
 if(enabled&&s.length()>4&&s[3]==' '){
  reserved();String q=s.substring(4);
  if(s[2]=='M')r=bridge(q);
  if(s[2]=='S')r=handle(q,remote);
 }
 Serial.printf("!%c %s\n",s[2],r.c_str());
 if(s[2]=='S'&&r=="INSTALLED"){Serial.flush();delay(350);ESP.restart();}
}
#endif
}
