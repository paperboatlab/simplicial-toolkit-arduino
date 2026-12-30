#!/usr/bin/env bash
# test.sh <folder with the three archives> [<work folder>]: the archives alone, unpacked somewhere else, in a folder
# whose name has spaces, build this repository's programs and pass its tests, send through the Uno's bootloader in
# the emulator, and give the board report's sizes and step time. Needs a C++20 compiler, CMake, libelf and SIMPLICIAL,
# a Simplicial checkout.
set -euo pipefail
: "${SIMPLICIAL:?a Simplicial checkout, which has the protocol}"

# the Uno's bootloader (GPL-2.0-or-later, from the Arduino AVR core 1.8.8), not kept here
optiboot_url=https://raw.githubusercontent.com/arduino/ArduinoCore-avr/1.8.8/bootloaders/optiboot/optiboot_atmega328.hex
optiboot_sha256=3fe5f1e25110ba20ca8ec7b520c1146417bcf864c80ebd960edeb16efa5b9a61
# the motor flow with avr-gcc 15.3.0 and the board's library compiled, as a release has it: bytes of flash and RAM, µs a
# step. -O2 is the program's own level; the library is built one way, so the two come out alike
flash_Os=7586
flash_O2=7586
ram=504
step_us=248

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
. "$here/pins.sh"
archives=$(cd "$1" && pwd)
mkdir -p "${2:-$archives/test}"
work=$(cd "${2:-$archives/test}" && pwd)
jobs=${JOBS:-$(getconf _NPROCESSORS_ONLN)}

tools="$work/some other folder/tools"
rm -rf "$tools" "$work/test-build" "$work/sizes"
mkdir -p "$tools"
for archive in "$archives"/avr-gcc-*.tar.gz "$archives"/avrdude-*.tar.gz "$archives"/avr-emulator-*.tar.gz; do
  tar -xzf "$archive" -C "$tools"
done
gcc="$tools/avr-gcc"
dude="$tools/avrdude"
emulator="$tools/avr-emulator"
python3 -I "$here/pack.py" check "$gcc"
python3 -I "$here/pack.py" check "$dude"
python3 -I "$here/pack.py" check "$emulator"

echo "== what the programs ask of this computer"
programs() {
  find "$gcc/bin" "$gcc/avr/bin" "$gcc/libexec" "$dude/bin" "$emulator/bin" -type f -print
}
if [ "$(uname -s)" = Darwin ]; then
  programs | while IFS= read -r f; do
    [ "$(od -An -tx1 -N4 "$f" | tr -d ' ')" = cffaedfe ] || continue
    codesign --verify "$f"
    own=$(otool -D "$f" | tail -n +2)  # a plugin names itself in the list too
    if otool -L "$f" | tail -n +2 | grep -v -E '^[[:space:]]+(/usr/lib/|/System/Library/)' |
      grep -v -F "${own:-$(printf '\001')}" >&2; then
      echo "$f needs a library that isn't macOS's own" >&2
      exit 1
    fi
    made_for=$(otool -l "$f" | awk '$1 == "minos" { print $2; exit }')
    case $made_for in 14 | 14.*) ;; *) echo "$f is made for macOS $made_for, not 14" >&2 && exit 1 ;; esac
  done
else
  newest=$(programs | while IFS= read -r f; do
    [ "$(od -An -tx1 -N4 "$f" | tr -d ' ')" = 7f454c46 ] || continue
    if readelf -d "$f" | grep NEEDED | grep -v -E '\[(libc\.so\.6|libm\.so\.6|libdl\.so\.2|libgcc_s\.so\.1|ld-linux[^]]*)\]' >&2; then
      echo "$f needs more than glibc and libgcc_s" >&2
      exit 1
    fi
    readelf -W --version-info "$f" | grep -o 'GLIBC_[0-9.]*' || true
  done | sort -Vu | tail -1)
  echo "newest glibc asked for: $newest"
  [ "$(printf '%s\nGLIBC_2.34\n' "$newest" | sort -V | tail -1)" = GLIBC_2.34 ]
fi

# avrdude finds the configuration file beside itself, wherever it lies (it can't open the port, and says so)
said=$("$dude/bin/avrdude" -vvvvv -c arduino -p m328p -P /nonexistent 2>&1 || true)
grep '^sysconfig = .*some other folder/tools/avrdude/etc/avrdude\.conf$' <<<"$said"

echo "== simavr and the bootloader"
libelf_for_make=()
if [ "$(uname -s)" = Darwin ]; then
  # macOS has no libelf: LIBELF says where one is, else Homebrew's. simavr is told directly, without its own guesses
  libelf=${LIBELF:-$(brew --prefix libelf)}
  export LIBRARY_PATH="$libelf/lib"  # for the repository's test of the emulator too
  libelf_for_make=(HOMEBREW_PREFIX=/nonexistent
    "C_LIBELF=-DHAVE_LIBELF=1 -I$libelf/include -I$libelf/include/libelf" "LD_LIBELF=-L$libelf/lib -lelf")
fi
[ -d "$work/simavr/.git" ] || simavr_into "$work/simavr"
make -C "$work/simavr/simavr" libsimavr ${libelf_for_make[@]+"${libelf_for_make[@]}"} >"$work/simavr.log" 2>&1 ||
  { tail -50 "$work/simavr.log" && exit 1; }
curl -fsSL --connect-timeout 30 --max-time 300 --retry 5 -o "$work/optiboot_atmega328.hex" "$optiboot_url"
[ "$(sha256 "$work/optiboot_atmega328.hex")" = "$optiboot_sha256" ]

echo "== the repository's programs and tests, built by the unpacked tools"
cmake -S "$repo" -B "$work/test-build" -DAVR_GCC="$gcc" -DSIMAVR="$work/simavr" -DAVRDUDE="$dude" \
  -DOPTIBOOT="$work/optiboot_atmega328.hex" -DEMULATOR="$emulator/bin/avr-emulator" -DSIMPLICIAL="$SIMPLICIAL"
cmake --build "$work/test-build" -j "$jobs"
ctest --test-dir "$work/test-build" --output-on-failure -V | tee "$work/ctest.log"
# all of the licence, sim, emulator and upload ran and passed; CMake 4 no longer says "0 tests failed"
grep -qE '100% tests passed(, 0 tests failed)? out of 4' "$work/ctest.log"

echo "== sizes and step time against the board's report, within 2 %"
within() {  # <name> <got> <the report's>
  echo "$1: $2 (report: $3)"
  awk -v got="$2" -v want="$3" 'BEGIN { exit !(got >= want * 0.98 && got <= want * 1.02) }'
}
bytes() {  # <program.elf> <section>...: their sizes added up
  local elf=$1
  shift
  "$gcc/bin/avr-size" -A "$elf" | awk -v names=" $* " 'index(names, " " $1 " ") { sum += $2 } END { print sum }'
}
for opt in Os O2; do
  AVR_GCC="$gcc" SIMPLICIAL="$SIMPLICIAL" LIBRARY="$work/test-build/library/libsimplicial_uno.a" OPT=-$opt \
    sh "$repo/tools/avr-build.sh" "$work/sizes/$opt" "$repo/tests/programs/motor_speed.cpp"
done
ok=0
within "flash at -Os" "$(bytes "$work/sizes/Os/program.elf" .text .data)" "$flash_Os" || ok=1
within "flash at -O2" "$(bytes "$work/sizes/O2/program.elf" .text .data)" "$flash_O2" || ok=1
within "RAM" "$(bytes "$work/sizes/Os/program.elf" .data .bss .noinit)" "$ram" || ok=1
step=$(sed -n "s/.*the flow's step: \([0-9]*\) us on average.*/\1/p" "$work/ctest.log")
within "step in the emulator, µs" "$step" "$step_us" || ok=1
exit $ok
