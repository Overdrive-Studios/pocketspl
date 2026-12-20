from pathlib import Path
import shutil
for m in (True,False):
 name='PocketSPL' if m else 'PocketSPL-Sign'
 folder=Path('../../src-usb')/name
 folder.mkdir(exist_ok=True,parents=True)
 shutil.copy('service.h',folder)
 s=Path('../firmware',name,name+'.ino').read_text()
 def rep(a,b):
  global s
  assert s.count(a)==1,a
  s=s.replace(a,b)
 if m:
  rep('#define FW_VERSION "2.1.8"','#define FW_VERSION "2.1.9"')
  rep('void readDisplayReply(){','#define PS_METER\n#include "service.h"\nextern bool updBusy;\nvoid readDisplayReply(){')
  rep('static char rx[64];static unsigned n=0;','static char rx[448];static unsigned n=0;')
  rep('if(n<38||n>48','if(rx[0]==\'!\'){Service::incoming(String(rx+1),updBusy);continue;}\n    if(n<38||n>48')
  rep('if(feedStarted)readDisplayReply();','if(feedStarted)readDisplayReply();\n  if(Service::busy()){delay(1);return;}')
  rep('Serial1.begin(115200','Serial1.setRxBufferSize(1024);Serial1.begin(115200')
  s=s.replace('overdrive-studios.github.io/pocketspl/latest.json','overdrive-studios.github.io/pocketspl/ps1s/latest.json').replace('overdrive-studios.github.io/pocketspl/sign-latest.json','overdrive-studios.github.io/pocketspl/ps1s/sign-latest.json')
 else:
  rep('#define SIGN_VERSION "2.1.13"','#define SIGN_VERSION "2.1.14"')
  rep('String cmdBuf;','#include "service.h"\nString cmdBuf;')
  rep('command(cmdBuf);','if(cmdBuf.startsWith("!!")) Service::usb(cmdBuf,productLocked&&!setupMode&&!testMode);else command(cmdBuf);')
  rep('cmdBuf.length() < 160','cmdBuf.length() < (cmdBuf.startsWith("!!")?440:160)')
  rep('if (!updating) { buttons(); serialIn(); }','if (!updating) { if(!Service::reserved())buttons();serialIn(); }\n  static bool dark=false; if(Service::reserved()){if(!dark)matrix.darkForUpdate();dark=true;delay(1);return;}dark=false;')
 s=s.replace('Overdrive-Studios/pocketspl/auto/','Overdrive-Studios/pocketspl/auto/ps1s/')
 (folder/(name+'.ino')).write_text(s)
