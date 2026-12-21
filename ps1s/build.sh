#!/bin/bash
set -e
cd "$(dirname "$0")"
export PS1S_OUT="${PS1S_OUT:-$PWD/../build/integrated}"
python3 generate.py
for model in PocketSPL-Sign PocketSPL; do
  args=()
  if [ "$model" = PocketSPL ]; then
    board=adafruit_feather_esp32s3_nopsram
    args=(--build-property build.partitions=default_8MB --build-property upload.maximum_size=3342336)
  else
    board=adafruit_matrixportal_esp32s3
  fi
  # Keep this computer's folder names (user name etc.) out of the published files.
  args+=(--build-property "compiler.c.extra_flags=-ffile-prefix-map=$HOME=~" --build-property "compiler.cpp.extra_flags=-ffile-prefix-map=$HOME=~")
  "${CLI:-arduino-cli}" compile --jobs 5 --fqbn esp32:esp32:$board "${args[@]}" --build-path "$PS1S_OUT/build-$model" "$PS1S_OUT/$model"
done
