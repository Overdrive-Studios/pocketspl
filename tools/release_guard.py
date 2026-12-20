"""Check each independent feed before the Pages artifact is uploaded."""
import hashlib,json,re,sys,time
from pathlib import Path
from urllib.request import urlopen
FEEDS=('latest.json','sign-latest.json','ps1s/latest.json','ps1s/sign-latest.json')
def version(v):
 if not re.fullmatch(r'(?:0|[1-9][0-9]{0,2})(?:\.(?:0|[1-9][0-9]{0,2})){2}',v):raise ValueError('Invalid version '+v)
 return tuple(map(int,v.split('.')))
def guard(root,read):
 for name in FEEDS:
  before=json.loads(read(name));after=json.loads((root/name).read_bytes())
  a,b=version(before['version']),version(after['version'])
  if b<a:raise ValueError('Downgrade blocked for '+name)
  if b==a:
   path=after['url']
   if before['url']!=path or not re.fullmatch(r'(?:fw/)?[A-Za-z0-9.-]+\.bin',path):raise ValueError('Unexpected path '+path)
   url=(Path(name).parent/path).as_posix()
   if read(url)!=(root/url).read_bytes():raise ValueError('Reused version with different bytes for '+url)
  print(name,after['version'],'new' if b>a else 'unchanged')
if __name__=='__main__':
 def live(name):
  with urlopen('https://overdrive-studios.github.io/pocketspl/'+name+'?release='+str(time.time_ns()),timeout=45) as r:return r.read()
 guard(Path(sys.argv[1]),live)
