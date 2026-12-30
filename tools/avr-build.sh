#!/bin/sh
# Builds a program for an Uno R3 with the board's library as the package holds it, as the toolkit's Run does.
#   AVR_GCC=<the toolchain's folder> SIMPLICIAL=<a Simplicial checkout> [BOARD=<the package's board folder>]
#     [LIBRARY=<libsimplicial_uno.a, BOARD's without it: library.sh builds it>] [OPT=-Os] [STD=gnu++17] [DEFS=-DX=1]
#     [MODEL=1] avr-build.sh <out folder> <program.cpp>...
# With MODEL, a model is behind the pins, as in a run of Simplicial with one.
# Writes <out>/program.elf and <out>/program.hex.
set -eu
: "${AVR_GCC:?the folder of avr-gcc, the one with bin/ in it}"
: "${SIMPLICIAL:?a Simplicial checkout, which has the protocol}"
lib="${BOARD:-$(cd "$(dirname "$0")/../engine/toolkit/toolkit-for-arduino/board" && pwd)}"
library="${LIBRARY:-$lib/libsimplicial_uno.a}"
out="$1"
shift
mkdir -p "$out"
# as Simplicial does: the line's protocol goes beside the program
cp "$SIMPLICIAL/engine/boards/include/paperboat/boards/board_protocol.h" "$out/simplicial_protocol.h"

flags="-mmcu=atmega328p -DF_CPU=16000000UL -std=${STD:-gnu++17} ${OPT:--Os} -flto -ffunction-sections -fdata-sections
  -fno-exceptions -fno-threadsafe-statics -mrelax -Wall -Wextra -Werror -I$lib -I$out ${DEFS:-}"

"$AVR_GCC/bin/avr-g++" $flags -c "$lib/simplicial_main.cpp" -o "$out/main.o"

programs=""
for f in "$@"; do
  o="$out/$(basename "$f" .cpp).program.o"
  "$AVR_GCC/bin/avr-g++" $flags -c "$f" -o "$o"
  programs="$programs $o"
done

# Simplicial's file for the pins' values, linked as it is, before the library: what a program calls of the pins is then
# there already, so the library's own parts for the pins stay out, and the core's weak references find Simplicial's
line=""
if [ -n "${MODEL:-}" ]; then
  line="$out/line.o"
  "$AVR_GCC/bin/avr-g++" $flags -c "$SIMPLICIAL/engine/boards/program/simplicial_pins_line.cpp" -o "$line"
fi

"$AVR_GCC/bin/avr-g++" $flags -Wl,--gc-sections $programs "$out/main.o" $line "$library" -lm -o "$out/program.elf"
"$AVR_GCC/bin/avr-objcopy" -O ihex -R .eeprom "$out/program.elf" "$out/program.hex"
