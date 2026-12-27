#!/usr/bin/env bash
# Fetches additional Linux x86_64 libretro cores that are NOT redistributed in this repo
# due to non-commercial or restrictive upstream licenses.
set -euo pipefail

DEST="$(cd "$(dirname "$0")" && pwd)/cores"
BASE="https://buildbot.libretro.com/nightly/linux/x86_64/latest"
mkdir -p "$DEST"

CORES=("genesis_plus_gx" "picodrive" "snes9x")
if [ "$#" -gt 0 ]; then
  CORES=("$@")
fi

for core in "${CORES[@]}"; do
  out="$DEST/${core}_libretro.so"
  if [ -f "$out" ]; then
    echo "[skip] $core (already present)"
    continue
  fi
  echo "[fetch] $core ..."
  tmp="$(mktemp)"
  curl -fsSL "$BASE/${core}_libretro.so.zip" -o "$tmp"
  unzip -qo "$tmp" -d "$DEST"
  rm -f "$tmp"
  echo "[ok] $out"
done
