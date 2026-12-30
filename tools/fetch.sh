#!/bin/sh
# fetch.sh PACKAGES: what the trial installs, into PACKAGES: the newest releases of Simplicial and, on Linux, of
# Paperboat, and the board's tools. package.sh then makes the package file. Needs gh, signed in.
# With PUBLISHED=true only Paperboat's packages: Simplicial and the toolkit are then installed by name.
set -eu
repo=paperboatlab/simplicial-toolkit-arduino
mkdir -p "$1"
packages="$(cd "$1" && pwd)"

if [ "$(uname -s)" = Darwin ]; then
  platform=darwin-arm64
else
  platform=linux-x86_64
  gh release download -R paperboatlab/paperboat -p 'paperboat-cli_*.deb' -p 'paperboat-cli-*.rpm' -D "$packages" --clobber
fi
[ "${PUBLISHED:-}" != true ] || exit 0
gh release download -R paperboatlab/simplicial -p 'simplicial-*.tar.gz' -D "$packages" --clobber
gh release download tools-15.3.0 -R "$repo" -p "*-$platform.tar.gz" --clobber \
  -D "$packages/web/github.com/$repo/releases/download/tools-15.3.0"
gh release download tools-15.3.0-2 -R "$repo" -p "avr-emulator-*-$platform.tar.gz" --clobber \
  -D "$packages/web/github.com/$repo/releases/download/tools-15.3.0-2"
