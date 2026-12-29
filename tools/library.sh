#!/bin/sh
# library.sh [OUT]: builds libsimplicial_uno.a, the board's library as the package holds it, from library/.
# OUT is the folder it goes to, the package's board/ without it.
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
# as Simplicial names it in a build
cp "$SIMPLICIAL/engine/boards/include/paperboat/boards/board_protocol.h" "$work/simplicial_protocol.h"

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
