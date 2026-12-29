#!/bin/bash
# Runs the WHOLE meter program on a computer: pretend mic, screen, WiFi, storage, clock and phones (sim.h), driven by drive.cpp.
#   bash tests/sim/run.sh [random lives]     needs arduino-cli with the esp32 core, the Adafruit GFX library and g++
# story: a battery meter's evening, readings and logs checked against what was "played". extras: venues, logo, signs, full storage,
# updates, factory reset. cut: power lost at each storage step. fuzz: random phones, buttons, USB commands, faults and dropouts.
# The sign: pair.cpp runs the real meter program and the real sign program side by side. ps1s = the two boards of a PS-1S on their
# cable (readings, limit alarm, damaged cable, WiFi details, calibration and updates through the display), stage = a meter and a stage
# sign on venue WiFi (finding, pairing codes, outages, uploads, removal, automatic update). Then random lives of both.
# Longer ones, by hand: "sim soak" (60 h across the 49.7-day clock rollover) and "sim venue" (three nights at a venue).
set -eu
lives=${1:-60}; root=$(cd "$(dirname "$0")/../.." && pwd); here="$root/tests/sim"; w=$(mktemp -d); trap 'rm -rf "$w"' EXIT
gfx=${GFX:-$(find "$(arduino-cli config get directories.user)" -name Adafruit_GFX.cpp -printf '%h\n' | head -1)}
mkdir -p "$w/inc/mbedtls" "$w/inc/driver" "$w/st"; cp "$here"/*.h "$w/inc/"; cp "$here"/drive.cpp "$here"/tests.inc "$w/"
for h in Arduino.h esp_heap_caps.h mdns.h SPI.h esp_rom_crc.h Wire.h WiFi.h WebServer.h ESPmDNS.h Preferences.h Update.h LittleFS.h esp_wifi.h esp_netif.h esp_ota_ops.h esp_partition.h driver/i2s.h NetworkClientSecure.h HTTPClient.h StreamString.h esp_app_desc.h mbedtls/ecdsa.h mbedtls/ecp.h mbedtls/sha256.h nvs.h esp_system.h esp_core_dump.h Print.h Adafruit_I2CDevice.h Adafruit_SPIDevice.h; do echo '#include "sim.h"' > "$w/inc/$h"; done
cp "$root"/firmware/PocketSPL/*.h "$root/ps1s/service.h" "$w/"
if [ -n "${METER_CPP:-}" ]; then cp "$METER_CPP" "$w/meter.cpp"; else arduino-cli compile --preprocess --fqbn esp32:esp32:adafruit_feather_esp32s3_nopsram "$root/firmware/PocketSPL" > "$w/meter.cpp"; fi
python3 - "$root/firmware/PocketSPL/PocketSPL.ino" "$w" <<'P'
import re,sys
s=open(sys.argv[1]).read(); w=sys.argv[2]
k=sorted(set(re.findall(r'server\.(?:hasArg|arg)\("([^"]+)"',s))); p=sorted(set(re.findall(r'server\.on\("([^"]+)"',s)))+['/nope']
open(w+'/keys.inc','w').write(','.join('"%s"'%x for x in k)); open(w+'/paths.inc','w').write(','.join('"%s"'%x for x in p))
P
cd "$w"; X="-std=gnu++2b -w -DARDUINO_ARCH_ESP32 -DARDUINO_ADAFRUIT_FEATHER_ESP32S3_NOPSRAM -DARDUINO=10800 -Iinc -I$gfx -I."; S="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined"
g++ $X $S drive.cpp "$gfx/Adafruit_GFX.cpp" -o san & g++ $X $S -DPOCKETSPL_INTEGRATED=1 drive.cpp "$gfx/Adafruit_GFX.cpp" -o sanI & wait
g++ $X -O2 drive.cpp "$gfx/Adafruit_GFX.cpp" -o fast
./fast story; ./san again; for l in 1 2 3; do ./san extras 1 st/x $l; done
for i in $(seq 1 45); do ./fast cut $i st/c$i 0 >/dev/null; ./fast cut $i st/c$i $i >> cut.log; ./fast cut $i st/c$i -1 >> cut.log || { tail -5 cut.log; exit 1; }; done; echo "power cut at 45 different storage steps: nothing lost"
export ASAN_OPTIONS=detect_leaks=0
seq 1 "$lives" | xargs -P"$(nproc)" -I{} sh -c 'e=./san; [ $(({} % 3)) = 0 ] && e=./sanI; $e fuzz {} "" 60 > f{}.txt 2>&1 || { tail -15 f{}.txt; exit 255; }'
echo "$lives random lives, both meter builds: passed"
# ---------- meter + sign ----------
mkdir -p inc/sgn sgn shots; for h in DNSServer.h Adafruit_Protomatter.h; do echo '#include "sim.h"' > inc/$h; done; cp "$here"/pair.* .
for h in "$root"/firmware/PocketSPL-Sign/*.h "$root/ps1s/service.h"; do sed 's/#pragma once//; s/extern "C" bool/bool/' "$h" > "sgn/$(basename "$h")"; done
if [ -n "${SIGN_CPP:-}" ]; then cp "$SIGN_CPP" sgn/sign.cpp; else arduino-cli compile --preprocess --fqbn esp32:esp32:adafruit_matrixportal_esp32s3 "$root/firmware/PocketSPL-Sign" > sgn/sign.cpp; fi
python3 "$here/same.py" meter.cpp,UpdateTrial.h,ImageRoute.h sgn/sign.cpp,sgn/UpdateTrial.h,sgn/ImageRoute.h same.inc
g++ $X -fpermissive $S -DPOCKETSPL_INTEGRATED=1 pair.cpp "$gfx/Adafruit_GFX.cpp" -o pairI & g++ $X -fpermissive $S pair.cpp "$gfx/Adafruit_GFX.cpp" -o pairS & wait
export ASAN_OPTIONS=detect_leaks=0:detect_stack_use_after_return=0
./pairI ps1s; ./pairS stage
seq 1 "$((lives / 2))" | xargs -P"$(nproc)" -I{} sh -c 'e=./pairI; [ $(({} % 2)) = 0 ] && e=./pairS; $e fuzz {} 60 > p{}.txt 2>&1 || { tail -15 p{}.txt; exit 255; }'
echo "$((lives / 2)) random lives of a meter and a sign together: passed"
