#!/usr/bin/env bash
# Fetch open-source third-party dependencies (zero game files).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
TP="$ROOT/third_party"
mkdir -p "$TP/stb"

if [ ! -d "$TP/SDL3-3.4.8" ]; then
  echo "[deps] Fetching SDL3 3.4.8..."
  curl -fsSL https://github.com/libsdl-org/SDL/releases/download/release-3.4.8/SDL3-3.4.8.tar.gz \
    | tar -xz -C "$TP"
fi

if [ ! -d "$TP/vkd3d-proton" ]; then
  echo "[deps] Fetching vkd3d-proton..."
  git clone --depth=1 --recursive https://github.com/HansKristian-Work/vkd3d-proton.git "$TP/vkd3d-proton"
fi

if [ ! -d "$TP/libadrenotools" ]; then
  echo "[deps] Fetching libadrenotools..."
  git clone --depth=1 --recursive https://github.com/bylaws/libadrenotools.git "$TP/libadrenotools"
fi

if [ ! -f "$TP/stb/stb_vorbis.c" ]; then
  echo "[deps] Fetching stb_vorbis.c..."
  curl -fsSL https://raw.githubusercontent.com/nothings/stb/master/stb_vorbis.c -o "$TP/stb/stb_vorbis.c"
fi

echo "[deps] All open-source dependencies ready."
