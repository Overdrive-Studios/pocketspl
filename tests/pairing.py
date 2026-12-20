from pathlib import Path
import subprocess, tempfile
src=Path('firmware/PocketSPL-Sign/PocketSPL-Sign.ino').read_text()
meter=Path('firmware/PocketSPL/PocketSPL.ino').read_text()
def block(start,end):return src[src.index(start):src.index(end,src.index(start))]
code=r'''
#include <string>
#include <cassert>
#include <cstdint>
#include <cctype>
struct String:std::string {
 using std::string::string;
 String(const std::string& a):std::string(a){}
 bool startsWith(String v)const{return find(v)==0;}
 void replace(String a,String b){if(find(a)!=npos)std::string::replace(find(a),a.size(),b);}
};
struct IPAddress{
 int i; IPAddress(int n=0):i(n){} IPAddress(int a,int,int,int):i(a){}
 bool operator==(IPAddress a){return i==a.i;}bool operator!=(IPAddress a){return i!=a.i;}
 bool fromString(String a){i=stoi(a);return true;}
};
struct {IPAddress localIP(){return 9;}IPAddress gatewayIP(){return 8;}} WiFi;
bool chooseMeter = false;
struct {String txt(int i,const char*){return idsForTest[i]?"PS-1":"";} bool idsForTest[2]={true,true}; int queryService(String,String){return 2;}IPAddress address(int i){return i+1;} IPAddress queryHost(String,int){return 0;}} MDNS;
String pairedId,meterSet,ids[3],A="A123456789AB",B="B987654321AB";
IPAddress meterIp;
''' + block('bool validPair(', '\n}',) + '\n}\n'+block('bool acceptsMeter(', '\n}')+'\n}\n'+r'''
struct { String uri(){return "/api/signlive";} String arg(String){return pairedId;}
 int status; void send(int n,String,String){status=n;} } server;
String current;
String licenceId(){return current;}
void route(){
''' + meter.split('void handleLive() {')[1].split('  if (server.hasArg("sign")')[0]+r'''
 server.status=200;
}
bool getLive(IPAddress ip,String& b,int){
 current=ids[ip.i]; if(!pairedId.length()) return !current.empty(); route();
 if(server.status!=200 || current.empty())return false;
 String s="{";
''' + next(x for x in meter.splitlines() if 's += licenceId();' in x and '/api/signlive' in x)+r'''
 b=s+"\"amb\":85}";
 return acceptsMeter(pairedId,b);
}
''' +block('bool findMeter() {','// ---------- reading')+r'''
''' +block('bool readingExpired(', 'struct DisplayReport ')+r'''
int main(){
 assert(readingExpired(true, 0));
 assert(!readingExpired(false, 749));
 assert(readingExpired(false,750));
 String b;
 ids[1]=A;ids[2]=B;
 assert(!findMeter() && chooseMeter);
 MDNS.idsForTest[0]=false;
 assert(findMeter() && meterIp.i==2 && !chooseMeter);
 MDNS.idsForTest[0]=true;
 for(int k=0;k<2;k++){
 pairedId=k?B:A; meterSet="";
 assert(findMeter() && ids[meterIp.i]==pairedId);
 IPAddress old=meterIp;
 std::swap(ids[1],ids[2]);
 assert(!getLive(old,b,0) && server.status==409);
 meterSet=std::to_string(old.i);
 assert(findMeter() && ids[meterIp.i]==pairedId);
 int good=meterIp.i;
 ids[good]=""; assert(!findMeter());
 ids[good]=pairedId; assert(findMeter() && meterIp.i==good);
 assert(!acceptsMeter(pairedId,"{\"amb\":80}"));
 assert(!acceptsMeter(pairedId,"{\"pair\":\""+ids[old.i]+"\",\"amb\":80}"));
 assert(!validPair("123")&&!validPair("123456789ABZ"));
 }
 assert(acceptsMeter("","{\"amb\":85}"));
}
'''
with tempfile.TemporaryDirectory() as d:
    base=Path(d)
    (base/'sim.cpp').write_text(code)
    subprocess.run(['c++','-std=c++17','-fsanitize=address,undefined',str(base/'sim.cpp'),'-o',str(base/'sim')],check=True)
    subprocess.run([str(base/'sim')],check=True)
print("Pairing, ambiguous discovery, network loss, IP swaps, recovery and timeout tests passed")
