"""tools/ps1s_publish.py: new version = this build, live version = its live bytes, committed version = the committed file."""
import hashlib, json, runpy, sys, tempfile, io
from pathlib import Path
import urllib.request
root = Path(__file__).resolve().parents[1]
models = json.loads((root / 'models.json').read_text())['targets']
v = {k: models[t]['version'] for k, t in (('M', 'integrated-meter'), ('S', 'integrated-display'))}
name = {k: 'PS1S-%s-%s.bin' % (k, v[k]) for k in v}
feed = {'M': 'latest.json', 'S': 'sign-latest.json'}
real = urllib.request.urlopen
def run(live):
    asked = []
    def fake(url, timeout=0):
        n = url.split('/ps1s/')[1].split('?')[0]; asked.append(n); return io.BytesIO(live[n])
    urllib.request.urlopen = fake
    with tempfile.TemporaryDirectory() as d:
        d = Path(d); (d / 'm').write_bytes(b'built meter'); (d / 's').write_bytes(b'built display'); (d / 'site').mkdir()
        old, sys.argv = sys.argv, ['x', str(d / 'm'), str(d / 's'), str(d / 'site')]
        try: runpy.run_path(str(root / 'tools' / 'ps1s_publish.py'))
        finally: sys.argv = old; urllib.request.urlopen = real
        out = {p.name: p.read_bytes() for p in (d / 'site' / 'ps1s').iterdir()}
    for line in out['SHA256SUMS'].decode().split('\n')[:-1]:
        h, n = line.split('  '); assert hashlib.sha256(out[n]).hexdigest() == h, n
    return out
def feeds(vm, vs): return {'latest.json': json.dumps({'version': vm, 'size': 10, 'notes': 'n', 'url': 'PS1S-M-%s.bin' % vm}).encode(), 'sign-latest.json': json.dumps({'version': vs, 'size': 12, 'notes': 'n', 'url': 'PS1S-S-%s.bin' % vs}).encode()}
committed = {k: (root / 'web' / 'ps1s' / name[k]).exists() for k in name}
if committed['M'] or committed['S']: print('PS-1S publishing: these versions are committed, nothing to rebuild'); sys.exit()
out = run(feeds('1.0.0', '1.0.0'))
assert out[name['M']] == b'built meter' and out[name['S']] == b'built display' and json.loads(out['latest.json'])['version'] == v['M']
live = {**feeds(v['M'], v['S']), name['M']: b'live meter', name['S']: b'live display'}; live['latest.json'] = live['latest.json']
out = run(live)
assert out[name['M']] == b'live meter' and out[name['S']] == b'live display', 'a second release of the same version keeps the live files'
assert out['latest.json'] == live['latest.json']
try: run({**live, name['M']: b'half'})
except SystemExit: pass
else: raise AssertionError('a cut-off download must stop the release')
print('PS-1S publishing: new version from this build, live version kept byte for byte, cut-off download refused')
