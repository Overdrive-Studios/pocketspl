from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
m=Path('firmware/PocketSPL/PocketSPL.ino').read_text()
s=Path('firmware/PocketSPL-Sign/PocketSPL-Sign.ino').read_text()
def fn(t, name):
 a=t.index(name)
 return t[a:t.index('\n}',a)+2]+'\n'
code=r'''
#include <string>
#include <map>
#include <cassert>
#include <cstdint>
#include <cstdio>
using String=std::string;
uint32_t clockMs=UINT32_MAX-3000;
uint32_t millis(){return clockMs;}
unsigned long esp_random(){static unsigned long n=42;return n++;}
bool unlock=true;
bool pinOk(){return unlock;}
bool rejectCrossSite(){return false;}
String licenceId(){return "0123456789AB";}
struct Server {
 std::map<String,String> args;
 String body; int status;
 int address;
 String arg(String k){return args[k];}
 Server& client(){return *this;}
 int remoteIP(){return address;}
 void sendHeader(String,String){}
 void send(int st,String,String b){status=st;body=b;}
} server;
''' +fn(m,'bool validPin(')+fn(m,'bool tokenOk(')+fn(s,'bool codeAllowed(')+m[m.index('struct ScreenInvite {'):m.index('void handleSignKey() {')]+r'''
void hello(int n,String result=""){
 server.address=n;
 server.args={{"sn","SIGN-"+std::to_string(n)},{"ticket",String(32,'a'+n)},{"result",result}};
 signInvitation();
 assert(server.status==200);
}
void enter(String key,String digits){
 server.args={{"id",key},{"code",digits}};
 submitSignCode();
}
int main(){
 hello(1);hello(2);
 assert(invitations[0].handle!=invitations[1].handle);
 String handle=invitations[0].handle;
 unlock=false;enter(handle,"012345");assert(server.status==403);
 unlock=true;enter(handle,"12345");assert(server.status==400);
 enter(handle,"012345");assert(server.status==200);
 String out;addInvitations(out);
 assert(out.find("012345")==String::npos && out.find(String(32,'b'))==String::npos);
 hello(2);assert(server.body==licenceId());
 hello(1);assert(server.body==licenceId()+":012345");
 assert(!codeAllowed(1,0,"012345","123456"));
 hello(1,"wrong");assert(invitations[0].status=="wrong");
 clockMs+=4000;
 enter(handle,"123456");assert(server.status==200);
 hello(1);assert(server.body==licenceId()+":123456");
 assert(codeAllowed(89999,2,"123456","123456"));
 assert(!codeAllowed(90000,0,"123456","123456"));
 assert(!codeAllowed(1,3,"123456","123456"));
 hello(1,"paired");assert(invitations[0].status=="paired");
 enter(handle,"123456");assert(server.status==409);
 clockMs+=17000;
 enter(invitations[1].handle,"123456");assert(server.status==409);
 puts("Two screens, PIN, code routing, retry, rollover, lockout, pairing and expiry passed");
}
'''
with TemporaryDirectory() as d:
 f=Path(d)/'test.cpp';f.write_text(code)
 subprocess.run(['c++','-std=c++17','-fsanitize=address,undefined',str(f),'-o',d+'/test'],check=True)
 subprocess.run([d+'/test'],check=True)
