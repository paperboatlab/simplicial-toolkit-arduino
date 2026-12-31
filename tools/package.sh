#!/bin/sh
# package.sh OUT: what a release gives out, from a clean copy of this commit's files (`package pack` takes everything in a
# folder, ignored build folders too). OUT gets arduino-<version>.tar.gz, the archive the index entry names,
# and, where Paperboat is, the package's file arduino-<version>.pbpkg. Both hold the board's file, the
# headers a written program includes, main(), the library compiled (also as the ZIP the Arduino app installs), the
# examples blink and motor-rig and the licence: no source of the library. The same commit makes the same archive.
#   PAPERBOAT=<the paperboat to pack with, `paperboat` without it>  AVR_GCC=<the compiler, compiler.sh's without it>
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
tree="$(mktemp -d)"
trap 'rm -rf "$tree"' EXIT
version="$(sed -n 's/^version *= *"\([^"]*\)".*/\1/p' "$root/paperboat-package.toml")"
host="$(sed -n 's/^host *= *">=\([^"]*\)".*/\1/p' "$root/paperboat-package.toml")"
name="arduino-$version"

# what goes out
mkdir "$tree/$name" "$tree/build"
git -C "$root" archive HEAD paperboat-package.toml LICENSE README.md engine examples | tar -x -C "$tree/$name"
rm -r "$tree/$name/examples/motor-current"  # it goes out by itself, with its station (rig-station.sh)

# the library, compiled from this commit's sources with the line to the board as the oldest Simplicial the package takes
# has it
git -C "$root" archive HEAD paperboat-package.toml library tools/library.sh engine | tar -x -C "$tree/build"
header=engine/boards/include/paperboat/boards/board_protocol.h
mkdir -p "$tree/simplicial/$(dirname "$header")"
raw=https://raw.githubusercontent.com/paperboatlab/simplicial
if ! curl -fsSL -o "$tree/simplicial/$header" "$raw/v$host/$header"; then
  # that Simplicial isn't released yet: its main has the line, but a release's files are never built with it
  [ "${GITHUB_REF_TYPE:-}" != tag ] || exit 1
  echo "package.sh: Simplicial $host isn't released: the line is taken from its main" >&2
  curl -fsSL -o "$tree/simplicial/$header" "$raw/main/$header"
fi
if [ -z "${AVR_GCC:-}" ]; then
  "$root/tools/compiler.sh" "$tree/avr-gcc"
  AVR_GCC="$tree/avr-gcc"
fi
AVR_GCC="$AVR_GCC" SIMPLICIAL="$tree/simplicial" \
  "$tree/build/tools/library.sh" "$tree/$name/engine/toolkit/arduino/board"

if command -v "${PAPERBOAT:-paperboat}" >/dev/null; then
  "${PAPERBOAT:-paperboat}" package pack "$tree/$name" --to "$out"
fi
# GNU tar, so on Linux, where releases are built: one folder, no dates, owners or umask of this computer
if [ "$(uname -s)" = Linux ]; then
  tar -C "$tree" --sort=name --mtime=@0 --owner=0 --group=0 --numeric-owner --mode=u=rwX,go=rX -cf - "$name" |
    gzip -n >"$out/$name.tar.gz"
fi
