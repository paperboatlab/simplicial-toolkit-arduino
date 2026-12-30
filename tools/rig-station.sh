#!/bin/sh
# rig-station.sh OUT: the motor rig as a built station, so that nobody needs OpenModelica to try a flow on it. Articula
# makes it from the model in examples/motor-rig, and OUT gets motor-rig-station.tar.gz, an example for Simplicial.
# Paperboat, Articula, Simplicial, omc, the Modelica Standard Library and this toolkit are installed, as a person has
# them. The station is checked before it is packed. .github/workflows/station.yml runs this for a release.
#   ARTICULA=<the articula to build with>, else the installed one
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$1"
out="$(cd "$1" && pwd)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
apps="${PAPERBOAT_HOME:-$HOME/.local/share/paperboat}/apps"
articula="${ARTICULA:-$apps/articula/bin/articula}"
folder="$work/motor-rig-station"
mkdir "$folder"
cp "$root/examples/motor-rig/MotorRig.mo" "$work/"
"$articula" export "$work/MotorRig.mo" --model MotorRig --as station --out "$folder/motor-rig.pst"
# A station that doesn't open ends here, as with a Paperboat whose build image lacks Simplicial's pin blocks
"$apps/simplicial/bin/simplicial" check "$folder/motor-rig.pst"
# Motor speed as it is, told that this station is its own: no other wire, block or number of it changes
python3 -I "$root/tools/tables.py" on-station "$root/examples/motor-speed/motor-speed.psf" "$folder/motor-speed.psf" \
  motor-rig motor-rig.pst
cat >"$folder/example.toml" <<'EOF'
# LicenseRef-Paperboat-Simplicial-Toolkit-for-Arduino
# What `paperboat example` lists, and what opens: the flow motor-speed.psf, on the station motor-rig.pst beside it.
kind        = "simplicial"
app         = "simplicial"
name        = "Motor rig station"
description = "The motor rig, ready to try a flow on, with Motor speed for it. It needs no OpenModelica"

[[check]]
pending = "a station runs until it is stopped, so a run without a window never ends"
EOF
tar -czf "$out/motor-rig-station.tar.gz" -C "$work" motor-rig-station
