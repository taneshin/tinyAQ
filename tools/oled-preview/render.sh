#!/usr/bin/env bash
# Renders all OLED screens to PNG files (4x scale) using the same U8g2 version
# and fonts as the firmware. Needs a C/C++ compiler and zlib, and the U8g2
# library fetched by PlatformIO (run `pio run` or `pio pkg install` once).
#
# Usage: tools/oled-preview/render.sh [output-dir]   (default: build/oled-preview)
# The README screenshots in docs/screens are produced with
#   tools/oled-preview/render.sh docs/screens
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
here="$root/tools/oled-preview"
out="${1:-$root/build/oled-preview}"
u8g2="$root/.pio/libdeps/nanoc6/U8g2/src"

if [ ! -d "$u8g2/clib" ]; then
  echo "U8g2 not found at $u8g2 - run 'pio pkg install' first" >&2
  exit 1
fi

obj="$root/.pio/oled-preview"
mkdir -p "$obj" "$out"

# The U8g2 C sources rarely change; compile them once.
for c in "$u8g2"/clib/*.c; do
  o="$obj/$(basename "${c%.c}").o"
  [ "$o" -nt "$c" ] || cc -O1 -c -I"$u8g2/clib" "$c" -o "$o"
done

c++ -std=c++17 -O1 -Wall -Wextra \
  -I"$here/stubs" -I"$root/src" -I"$u8g2" \
  "$here/preview.cpp" "$root/src/screens.cpp" "$root/src/air_quality.cpp" \
  "$root/src/oled_button_test/test_screens.cpp" \
  "$obj"/*.o -lz -o "$obj/preview"

"$obj/preview" "$out"
