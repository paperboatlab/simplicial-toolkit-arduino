#!/bin/sh
# library.sh [OUT]: builds libsimplicial_uno.a, the board's library as the package holds it, from library/, and with it
# the same library as the Arduino app installs it, for a sketch that Simplicial keeps: a ZIP, and the header by which
# such a sketch asks for it. Keep the sketch takes every file of board/, so both go with it.
# OUT is the folder they go to, the package's board/ without it.
#   AVR_GCC=<the toolchain's folder> SIMPLICIAL=<a Simplicial checkout, which has the line to the board>
# Plain machine code: LTO code would hold the source's paths and names, and only the compiler that made it reads it.
# No debug information, and of the names only those a program links to: a local one becomes s1, s2 and so on, as the
# code still points at it. The same compiler and sources make the same file, byte for byte.
set -eu
: "${AVR_GCC:?the folder of avr-gcc, the one with bin/ in it}"
: "${SIMPLICIAL:?a Simplicial checkout, which has the protocol}"
root="$(cd "$(dirname "$0")/.." && pwd)"
board="$root/engine/toolkit/toolkit-for-arduino/board"
mkdir -p "${1:-$board}"
out="$(cd "${1:-$board}" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
# as Simplicial writes it into a build of this board: what the board's file says of the line comes first. The library
# is compiled with these, so a program can't send more signals than it has room for
said() { sed -n "s/^$1 *= *\([0-9][0-9]*\).*/\1/p" "$board/../targets/uno-r3.toml"; }
{
  printf '#define SBP_BAUD %s\n#define SBP_SIGNALS %s\n' "$(said baud)" "$(said signals)"
  cat "$SIMPLICIAL/engine/boards/include/paperboat/boards/board_protocol.h"
} >"$work/simplicial_protocol.h"

objects=""
for source in "$root"/library/*.cpp; do
  object="$work/$(basename "$source" .cpp).o"
  "$AVR_GCC/bin/avr-g++" -mmcu=atmega328p -DF_CPU=16000000UL -std=gnu++17 -Os -ffunction-sections -fdata-sections \
    -fno-exceptions -fno-threadsafe-statics -mrelax -Wall -Wextra -Werror -I"$board" -I"$work" -c "$source" -o "$object"

  # Never strip these: it would drop the names (__do_copy_data, __do_clear_bss, __do_global_ctors) by which an object
  # asks the start code to set up its memory and run its constructors
  "$AVR_GCC/bin/avr-nm" --defined-only "$object" |
    awk '$2 ~ /^[tbdr]$/ && $3 !~ /^(\.L|L0)/ { print $3, "s" ++n }' >"$work/names"
  # a function's or a variable's own section is named after it too
  sections="$("$AVR_GCC/bin/avr-objdump" -h "$object" | awk -v names="$work/names" '
    BEGIN { while ((getline line <names) > 0) { split(line, word, " "); to[word[1]] = word[2] } }
    $2 ~ /^\.(text|bss|data|rodata)\./ {
      for (name in to) {
        kept = length($2) - length(name)
        if (kept > 0 && substr($2, kept) == "." name) print "--rename-section " $2 "=" substr($2, 1, kept) to[name]
      }
    }')"
  # shellcheck disable=SC2086  # each word is an argument, and no section has a space in its name
  "$AVR_GCC/bin/avr-objcopy" --redefine-syms="$work/names" $sections "$object"
  objects="$objects $object"
done

# an archive, so that a part nobody uses brings no interrupt handler with it; D: no dates or owners in it
rm -f "$out/libsimplicial_uno.a"
# shellcheck disable=SC2086
"$AVR_GCC/bin/avr-gcc-ar" rcsD "$out/libsimplicial_uno.a" $objects

# The Arduino app links a compiled library only when it is installed, not from beside a sketch. Its name there, which
# stands here and nowhere else:
arduino=SimplicialUno
# another archive, another number: a sketch says so when the installed library is not the one it was kept with
number="$(cksum <"$out/libsimplicial_uno.a" | cut -d' ' -f1)"
version="$(sed -n 's/^version *= *"\([^"]*\)".*/\1/p' "$root/paperboat-package.toml")"
zipped="$work/zip/$arduino"
mkdir -p "$zipped/src/atmega328p"
cp "$out/libsimplicial_uno.a" "$zipped/src/atmega328p/lib$arduino.a"
cp "$board/LICENSE" "$zipped/LICENSE"
printf '// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino\n#pragma once\n#define SIMPLICIAL_LIBRARY %s\n' "$number" \
  >"$zipped/src/$arduino.h"
cat >"$zipped/library.properties" <<END
name=$arduino
version=$version
author=paperboatlab
maintainer=paperboatlab
sentence=The board's library for a sketch that Simplicial keeps, on an Arduino Uno R3.
paragraph=See LICENSE.
category=Other
url=https://github.com/paperboatlab/simplicial-toolkit-for-arduino
architectures=avr
precompiled=true
END
# the same bytes from the same files: no dates, owners or umask of this computer, and one order
(
  cd "$work/zip"
  find "$arduino" -type d -exec chmod 755 {} +
  find "$arduino" -type f -exec chmod 644 {} +
  find "$arduino" -exec env TZ=UTC touch -t 198001010000 {} +
  rm -f "$out/$arduino.zip"
  find "$arduino" | LC_ALL=C sort | TZ=UTC zip -X -q "$out/$arduino.zip" -@
)
cat >"$out/simplicial_arduino.h" <<END
// LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
// Written by the package's build: what a sketch that Simplicial keeps needs to build in the Arduino app.
#include <$arduino.h>  // To fix this, choose Sketch > Include Library > Add .ZIP Library in the Arduino app and pick $arduino.zip from this sketch's folder.
#if SIMPLICIAL_LIBRARY != $number
#error "The installed $arduino library is not the one of this sketch: choose Sketch > Include Library > Add .ZIP Library and pick $arduino.zip from this sketch's folder."
#endif
END
