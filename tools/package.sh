#!/bin/sh
# package.sh OUT: the package file as a release has it, from a clean copy of this commit's files (`package pack` takes
# everything in a folder, ignored build folders too). OUT gets toolkit-for-arduino-<version>.pbpkg.
#   PAPERBOAT=<the paperboat to pack with>
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
out="$1"
tree="$(mktemp -d)"
trap 'rm -rf "$tree"' EXIT
git -C "$root" archive HEAD | tar -x -C "$tree"
"${PAPERBOAT:-paperboat}" package pack "$tree" --to "$out"
