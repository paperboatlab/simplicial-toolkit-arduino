#!/bin/sh
# rig-station.sh OUT: the example Motor current as a person gets it: the flow of examples/motor-current with the motor rig
# as a built station beside it, so that nobody needs OpenModelica to try it. Articula makes the station from the model in
# examples/motor-rig, and OUT gets motor-current.tar.gz, an example for Simplicial. Paperboat, Articula, Simplicial, omc,
# the Modelica Standard Library and this toolkit are installed, as a person has them. Before it is packed the flow is run
# on the station it goes out with. .github/workflows/station.yml runs this for a release.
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
cp "$root/examples/motor-current/example.toml" "$root/examples/motor-current/motor-current.psf" "$folder/"
cp "$root/examples/motor-rig/MotorRig.mo" "$work/"
"$articula" export "$work/MotorRig.mo" --model MotorRig --as station --out "$folder/motor-rig.pst"
# the flow as it is goes out; for this check, a copy that runs for three seconds. A station that doesn't open, or a flow
# that no longer fits its ports or pins, ends here
python3 -I "$root/tools/tables.py" run-for "$folder/motor-current.psf" "$folder/check.psf" 3
timeout 600 "$apps/simplicial/bin/simplicial" open "$folder/check.psf" --run >"$work/check.log" 2>&1 ||
  { cat "$work/check.log"; exit 1; }
python3 -I "$root/tools/tables.py" motor "$work/check.log" "Motor current on the built rig"
rm "$folder/check.psf"
tar -czf "$out/motor-current.tar.gz" -C "$work" motor-current
