#!/bin/bash
set -e
python3 generate.py
root=$(cd ../../ && pwd)
for model in PocketSPL-Sign PocketSPL; do
  args=()
  if [ "$model" = PocketSPL ]; then
    board=adafruit_feather_esp32s3_nopsram
    args=(--build-property build.partitions=default_8MB --build-property upload.maximum_size=3342336)
  else
    board=adafruit_matrixportal_esp32s3
  fi
  "${CLI:-arduino-cli}" compile --jobs 5 --fqbn esp32:esp32:$board "${args[@]}" --build-path "$root/build-usb-$model" "$root/src-usb/$model"
done
