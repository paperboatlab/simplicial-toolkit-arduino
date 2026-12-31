#!/bin/sh
# try-tables.sh WORK: the examples as a person has them: Blink, and Motor current on the motor rig's station, which
# Articula makes from the model. Then Motor current's program on an emulated Uno.
# .github/workflows/examples.yml runs it on a clean computer with Paperboat.
# WORK is a new folder for all this makes, Paperboat's own folders too. An app that is there already is used.
# No board is opened: every run here is on this computer, the last on an emulated Uno. The package is built from
# this commit first, so that the board's library and tools are there as a person has them (needs gh, signed in).
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$1"
work="$(cd "$1" && pwd)"
export PAPERBOAT_HOME="$work/paperboat"
# its own runtime folder too (a short path: sockets live in it), so that what runs here already is neither seen nor
# touched
PAPERBOAT_RUNTIME_DIR="$(mktemp -d)"
export PAPERBOAT_RUNTIME_DIR
station=""
trap '[ -z "$station" ] || kill "$station" 2>/dev/null || true; rm -rf "$PAPERBOAT_RUNTIME_DIR"' EXIT
simplicial="$PAPERBOAT_HOME/apps/simplicial/bin/simplicial"
articula="$PAPERBOAT_HOME/apps/articula/bin/articula"
tables() { python3 -I "$root/tools/tables.py" "$@"; }
# run FLOW LOG: the flow once, without a window
run() { timeout 600 "$simplicial" open "$1" --run >"$2" 2>&1 || { cat "$2"; exit 1; }; }

[ -x "$simplicial" ] || paperboat app install simplicial
sh "$root/tools/package.sh" "$work/package"
paperboat package install --from "$work"/package/arduino-*.pbpkg

# Alone, with Simplicial: Blink, and Motor current's flow with the motor that it has of its own, without a station
tables run-for "$root/examples/blink/blink.psf" "$work/blink.psf" 5
run "$work/blink.psf" "$work/blink.log"
tables blink "$work/blink.log"
tables run-for "$root/examples/motor-current/motor-current.psf" "$work/motor-current.psf" 3
run "$work/motor-current.psf" "$work/motor-current.log"
tables motor "$work/motor-current.log" "Motor current's flow with its own motor, simulated"

# Motor current: Articula makes the rig a station, which opens in Simplicial without Articula
[ -x "$articula" ] || paperboat app install articula
paperboat runtime pull omc
paperboat package install modelica-standard-library
ARTICULA="$articula" sh "$root/tools/rig-station.sh" "$work/station" >"$work/station.log" 2>&1 || { cat "$work/station.log"; exit 1; }
tar -xzf "$work/station/motor-current.tar.gz" -C "$work"
echo "Motor current, built: its station checks"

# As the example is, on this computer, the rig's model behind the pins (MIL)
tables run-for "$work/motor-current/motor-current.psf" "$work/motor-current/mil.psf" 3
run "$work/motor-current/mil.psf" "$work/mil.log"
tables motor "$work/mil.log" "Motor current, the rig's model behind the pins (MIL)" motor-rig

# The same flow and station, the program on an emulated Uno and the rig behind its pins (SIL)
port="$(tables free-port)"
"$simplicial" run "$work/motor-current/motor-rig.pst" --port "$port" >"$work/station-sil.log" 2>&1 &
station=$!
tables emulated "$work/motor-current/mil.psf" "$port" >"$work/sil.log" ||
  { cat "$work/station-sil.log" "$work/sil.log"; exit 1; }
kill "$station"
station=""
tables motor "$work/sil.log" "Motor current, its program on an emulated Uno (SIL)" motor-rig
