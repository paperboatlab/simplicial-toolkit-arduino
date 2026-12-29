#!/bin/sh
# compiler.sh OUT: the avr-gcc the package installs, into OUT (bin/ is inside it): the archive for this computer that
# paperboat-package.toml names, checked against its sum there. Needs gh, signed in.
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64) platform=linux-x86_64 ;;
  Linux-aarch64) platform=linux-arm64 ;;
  Darwin-arm64) platform=darwin-arm64 ;;
  *) echo "no avr-gcc for this computer" >&2 && exit 1 ;;
esac
line="$(grep -E "url = \"[^\"]*/avr-gcc-[^\"]*-$platform\.tar\.gz\"" "$root/paperboat-package.toml")"
url="$(echo "$line" | sed 's/.*url = "\([^"]*\)".*/\1/')"
sum="$(echo "$line" | sed 's/.*sha256 = "\([^"]*\)".*/\1/')"
file="$(basename "$url")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
gh release download "$(basename "$(dirname "$url")")" -R paperboatlab/simplicial-toolkit-for-arduino -p "$file" -D "$tmp"
sha256="sha256sum"
command -v sha256sum >/dev/null || sha256="shasum -a 256"  # a Mac
echo "$sum  $tmp/$file" | $sha256 -c -
mkdir -p "$1"
tar -xzf "$tmp/$file" -C "$1" --strip-components=1
