#!/bin/sh
# Builds a program for an Uno R3 with the board's library, as the toolkit's Run does.
#   AVR_GCC=<the toolchain's folder> SIMPLICIAL=<a Simplicial checkout> [BOARD=<the library's folder>] [OPT=-Os]
#     [STD=gnu++17] [DEFS=-DX=1] avr-build.sh <out folder> <program.cpp>...
# Writes <out>/program.elf and <out>/program.hex.
set -eu
: "${AVR_GCC:?the folder of avr-gcc, the one with bin/ in it}"
: "${SIMPLICIAL:?a Simplicial checkout, which has the protocol}"
lib="${BOARD:-$(cd "$(dirname "$0")/../engine/toolkit/toolkit-for-arduino/board" && pwd)}"
out="$1"
shift
mkdir -p "$out"
# as Simplicial does: the line's protocol goes beside the program
cp "$SIMPLICIAL/engine/boards/include/paperboat/boards/board_protocol.h" "$out/simplicial_protocol.h"

flags="-mmcu=atmega328p -DF_CPU=16000000UL -std=${STD:-gnu++17} ${OPT:--Os} -flto -ffunction-sections -fdata-sections
  -fno-exceptions -fno-threadsafe-statics -Wall -Wextra -Werror -I$lib -I$out ${DEFS:-}"

objects=""
for f in "$lib"/simplicial_core.cpp "$lib"/simplicial_pins.cpp "$lib"/simplicial_encoder.cpp \
  "$lib"/simplicial_servo.cpp "$lib"/simplicial_distance.cpp; do
  o="$out/$(basename "$f" .cpp).o"
  "$AVR_GCC/bin/avr-g++" $flags -c "$f" -o "$o"
  objects="$objects $o"
done
rm -f "$out/libboard.a"
# an archive, so that a part nobody uses brings no interrupt handler with it
"$AVR_GCC/bin/avr-gcc-ar" rcs "$out/libboard.a" $objects
"$AVR_GCC/bin/avr-g++" $flags -c "$lib/simplicial_main.cpp" -o "$out/main.o"

programs=""
for f in "$@"; do
  o="$out/$(basename "$f" .cpp).program.o"
  "$AVR_GCC/bin/avr-g++" $flags -c "$f" -o "$o"
  programs="$programs $o"
done

"$AVR_GCC/bin/avr-g++" $flags -Wl,--gc-sections $programs "$out/main.o" "$out/libboard.a" -lm -o "$out/program.elf"
"$AVR_GCC/bin/avr-objcopy" -O ihex -R .eeprom "$out/program.elf" "$out/program.hex"
