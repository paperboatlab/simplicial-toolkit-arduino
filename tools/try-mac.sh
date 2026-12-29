#!/bin/sh
# try-mac.sh: the trial on a Mac, in one line. Fetches what it installs, makes the package file and runs try-install.sh
# in a new folder, which leaves the Mac's own Paperboat folders alone. Needs Paperboat installed, git, and gh, signed in.
set -eu
[ $# -eq 0 ] || { sed -n '2,3p' "$0" >&2; exit 2; }
root="$(cd "$(dirname "$0")/.." && pwd)"
new="$(mktemp -d)"
"$root/tools/fetch.sh" "$new/packages"
"$root/tools/package.sh" "$new/packages"
git clone -q --depth 1 https://github.com/paperboatlab/simplicial "$new/simplicial"
"$root/tools/try-install.sh" "$new/packages" "$new/work" "$new/simplicial"
