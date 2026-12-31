#!/bin/sh
# rig-station.sh OUT: the example Motor current as a person gets it: the flow of examples/motor-current on the motor rig as a
# built station, so that nobody needs OpenModelica to try it. Articula makes the station from the model in
# examples/motor-rig, and OUT gets motor-current.tar.gz, an example for Simplicial. Paperboat, Articula, Simplicial, omc,
# the Modelica Standard Library and this toolkit are installed, as a person has them. The station is checked before it is
# packed. .github/workflows/station.yml runs this for a release.
#   ARTICULA=<the articula to build with>, else the installed one
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
apps="${PAPERBOAT_HOME:-$HOME/.local/share/paperboat}/apps"
articula="${ARTICULA:-$apps/articula/bin/articula}"
folder="$work/motor-current"
mkdir "$folder"
cp "$root/examples/motor-current/example.toml" "$folder/"
cp "$root/examples/motor-rig/MotorRig.mo" "$work/"
"$articula" export "$work/MotorRig.mo" --model MotorRig --as station --out "$folder/motor-rig.pst"
# A station that doesn't open ends here, as with a Paperboat whose build image lacks Simplicial's pin blocks
"$apps/simplicial/bin/simplicial" check "$folder/motor-rig.pst"
# the flow as it is, told that this station is its own: no other wire, block or number of it changes
python3 -I "$root/tools/tables.py" on-station "$root/examples/motor-current/motor-current.psf" "$folder/motor-current.psf" \
  motor-rig motor-rig.pst
tar -czf "$out/motor-current.tar.gz" -C "$work" motor-current
