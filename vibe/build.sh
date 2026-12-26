#!/bin/sh
# Builds MINIMALISM for VIBE FM (a native Vibe) with the VIBE FM SDK: vibe/minimalism/ -> vibe/build/minimalism.wasm + .zip
#   VIBE_SDK=/path/to/vibe-fm-sdk ZIG=/path/to/zig sh vibe/build.sh      (the SDK: github.com/Vibe-FM-SDK/vibe-fm-sdk,
#   Zig 0.13.0). Then: node "$VIBE_SDK/tools/vibe-check.mjs" vibe/build/minimalism.wasm
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SDK="${VIBE_SDK:?set VIBE_SDK to a clone of https://github.com/Vibe-FM-SDK/vibe-fm-sdk}"
sh "$SDK/tools/build.sh" "$HERE/minimalism"
mkdir -p "$HERE/build"
for f in minimalism.wasm minimalism.zip minimalism.json minimalism.png; do [ -f "$SDK/build/$f" ] && cp "$SDK/build/$f" "$HERE/build/"; done
echo "-> $HERE/build/minimalism.wasm, minimalism.zip"
