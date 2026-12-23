"""Stage integrated sketches without modifying stock sources or patching C++ strings."""
import os, shutil
from pathlib import Path
root=Path(__file__).resolve().parent.parent
out=Path(os.environ.get('PS1S_OUT',root/'build'/'integrated'))
for name in ('PocketSPL','PocketSPL-Sign'):
 src=root/'firmware'/name
 dest=out/name
 dest.mkdir(parents=True,exist_ok=True)
 for header in [src/'ImageRoute.h',src/'UpdateTrial.h',root/'ps1s'/'service.h']:
  shutil.copyfile(header,dest/header.name)
 ino=name+'.ino'
 (dest/ino).write_text('#define POCKETSPL_INTEGRATED 1\n'+(src/ino).read_text())
