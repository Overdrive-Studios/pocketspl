from pathlib import Path
import tempfile,subprocess
s=Path("firmware/PocketSPL-Sign/PocketSPL-Sign.ino").read_text()
def fn(start,end):
 i=s.index(start);return s[i:s.index(end,i)]
src=r'''
#include <string>
#include <cassert>
#include <cstdint>
#include <cstdio>
struct String:std::string {
 using std::string::string;
 String(const std::string& x):std::string(x){}
 bool startsWith(String x) const {return find(x)==0;}
 String substring(unsigned i) const{return substr(i);}
};
String pairedId,reply,stored;
bool haveMeter,unlinked;
char updKey[17];
int meterIp=1,http=0;
unsigned long esp_random(){return 7;}
bool readSmallResponse(int,String& r){r=reply;return true;}
struct Store {
 void putString(String,String v){stored=v;}
 String getString(String,String){return stored;}
 bool isKey(String){return stored.size()>0;}
} prefs;
'''+fn("bool validPair(","bool acceptsMeter(")+'''
void onResponse(int ip,int code){
'''+fn('  if (code==410','  bool ok = code == 200;')+'''
}
void reboot(){
 unlinked=false;
'''+fn('  pairedId = prefs.getString("pair"','  snprintf(AP_NAME')+'''
}
int main(){
 stored="123456789ABC";reboot();haveMeter=true;
 reply="removed:FFFFFFFFFFFF";onResponse(1,410);assert(!unlinked);
 reply="removed:123456789ABC";onResponse(2,410);assert(!unlinked);
 onResponse(1,409);assert(!unlinked);
 onResponse(1,410);assert(unlinked&&!haveMeter&&stored=="OFF");
 reboot();assert(unlinked&&pairedId.empty());
 puts("Sign ignores other meter and wrong address, accepts own removal, stays unlinked across reboot");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'test.cpp';p.write_text(src)
 subprocess.run(['c++','-std=c++17','-fsanitize=address,undefined',str(p),'-o',d+'/test'],check=True)
 subprocess.run([d+'/test'],check=True)
