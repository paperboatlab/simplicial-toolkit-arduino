#!/usr/bin/env bash
# sources.sh <out folder>: what goes out beside the tool archives because their programs are under the GPL: every
# released source they are built from, as fetched, and the scripts and workflow that build them, in
# avr-tools-sources.tar.gz.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
mkdir -p "$1"
out=$(cd "$1" && pwd)
. "$here/pins.sh"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
all=$work/avr-tools-sources
fetch "$all/sources"
simavr_into "$work/simavr"
git -C "$work/simavr" archive --format=tar.gz --prefix="simavr-$simavr_commit/" \
  -o "$all/sources/simavr-$simavr_commit.tar.gz" "$simavr_commit"
mkdir -p "$all/tools/toolchain" "$all/tools/emulator" "$all/.github/workflows"
cp "$here"/{build.sh,linux.sh,pack.py,pins.sh,sources.sh,test.sh,draft.sh} "$all/tools/toolchain/"
cp "$repo/tools/emulator/emulator.cpp" "$all/tools/emulator/"
cp "$repo/.github/workflows/tools.yml" "$all/.github/workflows/"
cp "$here/LICENSE" "$all/"
cat >"$all/README" <<EOF
The exact sources of the avr-gcc, avrdude and avr-emulator archives beside this one, and the scripts that build them.
sources/ holds the releases as their authors published them, and simavr's at the commit that was built; nothing in them
is changed. tools/emulator/ is our own program around simavr.
To build again, on Linux with docker: tools/toolchain/linux.sh build <folder>; on a Mac: tools/toolchain/build.sh <folder>.
EOF
python3 -I "$here/pack.py" pack "$all" "$out/avr-tools-sources.tar.gz"
