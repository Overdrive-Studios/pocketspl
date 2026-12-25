"""Make site/ps1s for the release build.
A PS-1S version that's already in web/ps1s is published exactly as committed (the bytes customers' units have).
A NEW version (models.json bumped, no committed file) is published from THIS cloud build, so every new PS-1S file can
be rebuilt from the repo by anyone: no more files built on one person's computer.
A version that's already live but was never committed keeps its live bytes: a rebuild of the same version is never
byte-for-byte the same, and release_guard.py would (rightly) stop the release.
  python3 tools/ps1s_publish.py <integrated meter .bin> <integrated display .bin> <site folder>"""
import hashlib, json, re, shutil, sys, time
from pathlib import Path
from urllib.request import urlopen
root = Path(__file__).resolve().parents[1]
models = json.loads((root / 'models.json').read_text())['targets']
notes = json.loads((root / 'ps1s' / 'notes.json').read_text())
built = {'M': Path(sys.argv[1]), 'S': Path(sys.argv[2])}
site = Path(sys.argv[3]) / 'ps1s'
shutil.copytree(root / 'web' / 'ps1s', site)
def live(name):
    with urlopen('https://overdrive-studios.github.io/pocketspl/ps1s/' + name + '?release=' + str(time.time_ns()), timeout=60) as r: return r.read()
def keep_live(site, feed, name, v, live):
    """True when this version is live already: its feed and file are copied as they are."""
    was = json.loads(live(feed))
    if was['version'] != v: return False
    data = live(name)
    if was['url'] != name or was['size'] != len(data): raise SystemExit('The live %s does not match its own details' % name)
    (site / name).write_bytes(data); (site / feed).write_bytes(live(feed))
    return True
feeds = {'M': ('integrated-meter', 'latest.json'), 'S': ('integrated-display', 'sign-latest.json')}
for k, (target, feed) in feeds.items():
    v = models[target]['version']
    name = 'PS1S-%s-%s.bin' % (k, v)
    if (site / name).exists():
        print(target, v, 'already released: publishing the committed file')
        continue
    if keep_live(site, feed, name, v, live):
        print(target, v, 'already live: keeping the live file')
        continue
    note = notes.get(k, {}).get(v)
    if not note: raise SystemExit('ps1s/notes.json has no note for %s %s' % (k, v))
    shutil.copyfile(built[k], site / name)
    data = (site / name).read_bytes()
    (site / feed).write_text(json.dumps({'version': v, 'size': len(data), 'notes': note, 'url': name}) + '\n')
    print(target, v, 'NEW: published from this cloud build,', len(data), 'bytes')
m = json.loads((site / 'latest.json').read_text()); s = json.loads((site / 'sign-latest.json').read_text())
page = (site / 'index.html').read_text()
page = re.sub(r'<!--FILES-->.*?<!--/FILES-->', '<!--FILES--><ul><li><a href="%s" download>Meter %s · Feather 8 MB</a></li>\n<li><a href="%s" download>Display %s · MatrixPortal S3</a></li></ul><!--/FILES-->'
              % (m['url'], m['version'], s['url'], s['version']), page, flags=re.S)
page = re.sub(r'<!--NOTES-->.*?<!--/NOTES-->', '<!--NOTES--><p>Meter %s: %s<br>Display %s: %s</p><!--/NOTES-->'
              % (m['version'], m['notes'], s['version'], s['notes']), page, flags=re.S)
(site / 'index.html').write_text(page)
sums = ['%s  %s' % (hashlib.sha256(p.read_bytes()).hexdigest(), p.name) for p in sorted(site.iterdir()) if p.name != 'SHA256SUMS' and p.is_file()]
(site / 'SHA256SUMS').write_text('\n'.join(sums) + '\n')
