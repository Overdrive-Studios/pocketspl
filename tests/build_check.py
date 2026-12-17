"""Check the three built images and the release workflow's archive guard."""
import json
import subprocess
import sys
from pathlib import Path

for path, size, tag, other in zip(sys.argv[1:], (3342336, 1966080, 2097152),
                                 (b"POCKETSPL-FLASH 8MB;", b"POCKETSPL-FLASH 4MB;", b"POCKETSPL-FW SIGN "),
                                 (b"POCKETSPL-FLASH 4MB;", b"POCKETSPL-FLASH 8MB;", b"POCKETSPL-FW PS-1 ")):
    image = Path(path).read_bytes()
    assert image[0] == 0xe9 and 100000 < len(image) <= size
    assert tag in image and other not in image
    print(tag.decode(), len(image), "bytes,", size-len(image), "free")
assert len(sys.argv) == 4
workflow = Path(".github/workflows/release.yml").read_text()
guard = workflow.split('echo "$NEW" | jq -e ')[1].split("'")[1]
row = {"v":"2.1.1", "url8":"fw/arc/PocketSPL-2.1.1-8mb.bin",
       "url4":"fw/arc/PocketSPL-2.1.1-4mb.bin"}
sign = {"v":"2.1.3", "url":"fw/arc/Sign-2.1.3.bin"}
for valid, file in [(True,sign["url"]), (False,"arbitrary.bin"), (False,"")]:
    sign["url"] = file
    result = subprocess.run(["jq","-e",guard], input=json.dumps({"meter":[row],"sign":[sign]}),
                            capture_output=True, text=True)
    assert result.returncode == (0 if valid else 1), result
print("Archive path guard passed")
