"""Offline compatibility and distribution checks, independent of the USB filename."""
from pathlib import Path
import json,re,hashlib,sys
root=Path(__file__).resolve().parents[1]
registry=json.loads((root/'models.json').read_text())
targets=registry['targets']
def check(ok,reason):
 if not ok: raise ValueError(reason)
def identity(data):
 def matches(expr):return [s.decode() for s in re.findall(expr,data)]
 return (matches(rb'POCKETSPL-FW (PS-1|SIGN) (?=\d)'),
         matches(rb'POCKETSPL-FW (?:PS-1|SIGN) (\d+\.\d+\.\d+)(?=;|\x00)'),
         matches(rb'POCKETSPL-FLASH ([48]MB);'),matches(rb'PS1S-USB-([MS]/\d+\.\d+\.\d+);'))
def validate(key,data,version=None):
 t=targets[key];v=version or t['version']
 check(100000<len(data)<=t['max'] and data[0]==233,key+' size/header mismatch')
 role,versions,flash,service=identity(data)
 check(role==[t['role']] and versions==[v],key+' role/version mismatch')
 check(set(flash)==({t["flash"]} if "flash" in t else set()),key+' flash mismatch')
 check(service==([t['marker']+'/'+v] if 'marker' in t else []),key+' product mismatch')
 check((b'/auto/ps1s/' in data)==('marker' in t),key+' approval channel mismatch')
 if key.startswith('integrated'):
  check(b'/auto/auto.json' not in data,key+' standard approval URL')
 if key=='integrated-meter':
  check(all(('pocketspl/'+targets[x]['feed']).encode() in data for x in registry['products']['PS-1S']['targets']),key+' missing integrated feeds')
def verify_site(folder,keys):
 for key in keys:
  t=targets[key];p=folder/t['feed'];m=json.loads(p.read_text())
  v=m['version'];check(re.fullmatch(r'\d+\.\d+\.\d+',v),key+' invalid version')
  exp={'meter8':'fw/PocketSPL-','sign':'fw/Sign-','integrated-meter':'PS1S-M-','integrated-display':'PS1S-S-'}[key]+v+'.bin'
  check(m['url']==exp,key+' path mismatch')
  data=(p.parent/exp).read_bytes()
  check(m['size']==len(data),key+' manifest size mismatch')
  validate(key,data,v)
  print('Catalogue',key,v,len(data))
def standard(key):
 print(targets[key]['version'])
def run():
 check(registry['products']['PS-1']['targets']==registry['products']['PS-1W']['targets']==['meter8'],'shared route')
 check(registry['products']['PS-1S']['targets']==['integrated-meter','integrated-display'],'invalid integrated pair')
 check(registry['products']['PS-SIGN']['targets']==['sign'] and registry['products']['legacy4']['targets']==['recovery4'],'sign/recovery mapping')
 check(len({t['feed'] for t in targets.values()})==5 and targets['recovery4']['feed'] is None,'overlapping feeds')
 for model in registry['products']:
  if model!='legacy4':check((root/'web/guides'/(model+'.pdf')).is_file(),'missing guide '+model)
 for name,define,k1,k2,notes in [('PocketSPL','FW_VERSION','meter8','integrated-meter','NOTES'),('PocketSPL-Sign','SIGN_VERSION','sign','integrated-display','SIGN_NOTES')]:
  s=(root/'firmware'/name/(name+'.ino')).read_text()
  check(re.findall(r'^#define '+define+r' "([^"]+)"',s,re.M)==[targets[k2]['version'],targets[k1]['version']],name+' source versions')
  check((root/'firmware'/(notes+'.txt')).read_text().startswith('v'+targets[k1]['version']+' - '),'notes disagree')
  check(s.count('.accepts(')==2,name+' all OTA paths must check family')
 recovery=root/'recovery/4mb'
 for line in (recovery/'SHA256SUMS').read_text().splitlines():
  h,p=line.split();check(hashlib.sha256((recovery/p).read_bytes()).hexdigest()==h,'recovery changed')
 validate('recovery4',(recovery/'fw/PocketSPL-2.1.2-4mb.bin').read_bytes())
 # PS-1S: a committed (already released) version must check out; a newer one is built and published by the release build
 web=[k for k in ('integrated-meter','integrated-display') if json.loads((root/'web'/targets[k]['feed']).read_text())['version']==targets[k]['version']]
 for k in ('integrated-meter','integrated-display'):
  if k not in web:
   committed=json.loads((root/'web'/targets[k]['feed']).read_text())['version']
   check(tuple(map(int,targets[k]['version'].split('.')))>tuple(map(int,committed.split('.'))),k+' version must be newer than the released one')
   check(targets[k]['version'] in json.loads((root/'ps1s'/'notes.json').read_text())['M' if k=='integrated-meter' else 'S'],k+' needs a note in ps1s/notes.json')
 verify_site(root/'web',web)
 if len(sys.argv)==1:return
 check(len(sys.argv) in (3,5),'supply standard pair and optionally integrated pair')
 imgs=dict(zip(['meter8','sign','integrated-meter','integrated-display'],[Path(s).read_bytes() for s in sys.argv[1:]]))
 imgs['recovery4']=(recovery/'fw/PocketSPL-2.1.2-4mb.bin').read_bytes()
 for k,d in imgs.items():
  validate(k,d);print(k,len(d),'bytes;',targets[k]['max']-len(d),'free')
  for other in targets:
   if other==k:continue
   try:validate(other,d,targets[k]['version'])
   except ValueError:continue
   raise ValueError(k+' was accepted as '+other)
 print('All wrong-target combinations rejected, even with matching versions')
if __name__=='__main__':
 if len(sys.argv)==2:standard(sys.argv[1])
 else:run()
