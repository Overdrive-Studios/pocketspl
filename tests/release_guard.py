import sys,json,tempfile
from pathlib import Path
sys.path.insert(0,'.')
from tools.release_guard import FEEDS,guard
with tempfile.TemporaryDirectory() as d:
 root=Path(d);old={}
 for i,f in enumerate(FEEDS):
  p=root/f;p.parent.mkdir(exist_ok=True)
  name='build-'+str(i)+'.bin'
  p.write_text(json.dumps(dict(url=name,version='2.1.9')))
  old[f]=p.read_bytes()
  data=p.parent/name;data.write_bytes(b'live')
  old[data.relative_to(root).as_posix()]=b'live'
 guard(root,old.__getitem__)
 for f in FEEDS:
  p=root/f;m=json.loads(p.read_bytes());b=p.parent/m['url']
  for v,content in [('2.1.8',b'live'),('2.1.9',b'other')]:
   p.write_text(json.dumps(dict(m,version=v)));b.write_bytes(content)
   try:guard(root,old.__getitem__)
   except ValueError:pass
   else:raise AssertionError('should fail '+f)
  p.write_text(json.dumps(dict(m,version='2.1.10')))
 guard(root,old.__getitem__)
 print('Downgrade, changed bytes and numeric version order checks passed on all feeds')
