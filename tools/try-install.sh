#!/bin/sh
# try-install.sh PACKAGES WORK SIMPLICIAL: what a person does on a computer that has Paperboat and nothing to build with,
# install the package arduino, and what must then be there. try-clean.sh runs it in clean containers; on a Mac, run
# it by hand. PACKAGES holds Simplicial's archive (simplicial-*.tar.gz, for a Mac the one for darwin-arm64) and the
# package file (package.sh). Where PACKAGES has neither, both are installed by name, as a person does: what is published.
# PACKAGES/web, when there, stands in for downloads that have no public address yet.
# WORK is a new folder for all this makes, Paperboat's own folders too, so the computer's own are left as they are.
# SIMPLICIAL is a Simplicial checkout: the header of the line to the board, which Simplicial writes into every build.
set -u
packages="$(cd "$1" && pwd)"
mkdir -p "$2"
work="$(cd "$2" && pwd)"
simplicial_source="$(cd "$3" && pwd)"
root="$(cd "$(dirname "$0")/.." && pwd)"
export PAPERBOAT_HOME="$work/paperboat"
[ ! -d "$packages/web" ] || export PAPERBOAT_TEST_HTTPS="file://$packages/web"
failed=0

# check "what must hold" command...
check() {
  what="$1"
  shift
  if "$@" >"$work/last.log" 2>&1; then
    echo "ok      $what"
  else
    echo "FAILED  $what"
    tail -15 "$work/last.log" | sed 's/^/        /'
    failed=1
  fi
}

builders="cmake podman docker"
# a Mac has /usr/bin/gcc and make as stand-ins of Xcode's whether or not Xcode is there
[ "$(uname -s)" = Darwin ] || builders="$builders gcc g++ clang make ninja"
no_builder() {
  for tool in $builders; do
    ! command -v "$tool" || return 1
  done
}
check "there is nothing to build with here" no_builder

if [ -f "$(echo "$packages"/arduino-*.pbpkg)" ]; then
  if [ "$(uname -s)" = Darwin ]; then
    archive="$(ls "$packages"/simplicial-*darwin-arm64.tar.gz)"
  else
    archive="$(ls "$packages"/simplicial-*.tar.gz | grep -v darwin)"
  fi
  mkdir -p "$work/simplicial"
  tar -xzf "$archive" -C "$work/simplicial" --strip-components=1
  check "Simplicial installs" paperboat app install simplicial --from "$work/simplicial"
  check "the package arduino installs" paperboat package install --from "$packages"/arduino-*.pbpkg
  flows="blink"  # Motor current holds a station that a release makes: a package file of a commit hasn't it
else
  check "Simplicial installs" paperboat app install simplicial
  check "the package arduino installs, by name" paperboat package install arduino
  flows="blink motor-current"
fi

toolkit="$PAPERBOAT_HOME/toolkits/arduino"
avr="$PAPERBOAT_HOME/tools/avr-gcc"
avrdude="$PAPERBOAT_HOME/tools/avrdude"
examples="$PAPERBOAT_HOME/examples/arduino"
check "the board's file and compiled library are there" \
  test -f "$toolkit/targets/uno-r3.toml" -a -f "$toolkit/board/simplicial.h" -a -f "$toolkit/board/libsimplicial_uno.a"
check "the library for the Arduino app is there" \
  test -f "$toolkit/board/simplicial_arduino.h" -a -f "$(echo "$toolkit"/board/*.zip)"
for name in $flows; do
  check "the example $name is there, and listed" sh -c \
    'test -f "$1/$2/$2.psf" && paperboat example list --package arduino | grep -q "^arduino/$2 "' sh "$examples" "$name"
done
case "$flows" in
  *motor-current*) check "Motor current has the rig's station beside it" test -f "$examples/motor-current/motor-rig.pst" ;;
esac
check "the example motor-rig is there, and listed" sh -c \
  'test -f "$1/motor-rig/MotorRig.mo" && paperboat example list --package arduino | grep -q "^arduino/motor-rig "' sh "$examples"
check "the installed compiler runs" "$avr/bin/avr-g++" --version
check "the installed avrdude runs" "$avrdude/bin/avrdude" "-?"
check "the installed emulator runs" sh -c '"$1" 2>&1 | grep -q "^usage"' sh "$PAPERBOAT_HOME/tools/avr-emulator/bin/avr-emulator"
check "the installed compiler builds a program with the installed board library" \
  env AVR_GCC="$avr" BOARD="$toolkit/board" SIMPLICIAL="$simplicial_source" "$root/tools/avr-build.sh" \
  "$work/programs/blink_alone" "$root/tests/programs/blink_alone.cpp"
check "there is still nothing to build with here" no_builder

echo "not tried: a flow of Simplicial's, written and sent. Do that by hand: paperboat example open arduino/blink."
exit $failed
