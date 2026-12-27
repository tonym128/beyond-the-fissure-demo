#!/bin/sh
# Builds the game for both CHGame boards into dist/chgame/<board>/.
#   chgame/build.sh [-DBTF_REPLAY ...] [--out DIR] [--board rev0|rev1]
set -e
cd "$(dirname "$0")/.."
OUT=dist/chgame BOARDS="rev0 rev1" FLAGS=
while [ $# -gt 0 ]; do
  case $1 in --out) OUT=$2; shift 2;; --board) BOARDS=$2; shift 2;; *) FLAGS="$FLAGS $1"; shift;; esac
done
case "$FLAGS" in *BTF_PART*) ;; *) FLAGS="$FLAGS -DBTF_PART=0";; esac
for b in $BOARDS; do
  rm -f "$OUT/$b/BeyondTheFissure.ino.bin"      # or a failed build would pass for the last one
  arduino-cli compile -b CHGame:ch32v:$b:opt=oslto,rtlib=nano,periph=game,usb=uploadonly \
    --build-property "build.extra_flags=-DGFX_H=80$FLAGS" --build-path "$OUT/obj-$b" --output-dir "$OUT/$b" \
    chgame/BeyondTheFissure 2>&1 | grep -E "error|warning: |Sketch uses|Global variables|undefined" | sed "s/^/$b: /"
  test -f "$OUT/$b/BeyondTheFissure.ino.bin"
done
