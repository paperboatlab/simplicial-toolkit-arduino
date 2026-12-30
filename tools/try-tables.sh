#!/bin/sh
# try-tables.sh WORK: the examples as a person has them. Each alone, with its one app, then together, as far as the
# apps that are released go. .github/workflows/examples.yml runs it on a clean computer with Paperboat.
# WORK is a new folder for all this makes, Paperboat's own folders too. An app that is there already is used.
# Every run here is on this computer: no board is opened. The emulated Uno is tried by the tests (CMakeLists.txt).
set -eu
root="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$1"
work="$(cd "$1" && pwd)"
export PAPERBOAT_HOME="$work/paperboat"
# its own runtime folder too (a short path: sockets live in it), so that what runs here already is neither seen nor
# touched
PAPERBOAT_RUNTIME_DIR="$(mktemp -d)"
export PAPERBOAT_RUNTIME_DIR
trap 'rm -rf "$PAPERBOAT_RUNTIME_DIR"' EXIT
simplicial="$PAPERBOAT_HOME/apps/simplicial/bin/simplicial"
articula="$PAPERBOAT_HOME/apps/articula/bin/articula"
tables() { python3 -I "$root/tools/tables.py" "$@"; }
# run FLOW LOG: the flow once, without a window
run() { timeout 600 "$simplicial" open "$1" --run >"$2" 2>&1 || { cat "$2"; exit 1; }; }
# at_least VERSION APP: the installed app is that version or newer
at_least() {
  has="$("$2" --version | grep -o '[0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*' | head -1)"
  [ "$(printf '%s\n%s\n' "$1" "$has" | sort -V | head -1)" = "$1" ]
}

[ -x "$simplicial" ] || paperboat app install simplicial
paperboat toolkit install toolkit-for-arduino --path "$root/engine/toolkit/toolkit-for-arduino"

# Alone, with Simplicial
tables run-for "$root/examples/blink/blink.psf" "$work/blink.psf" 5
run "$work/blink.psf" "$work/blink.log"
tables blink "$work/blink.log"
tables run-for "$root/examples/motor-speed/motor-speed.psf" "$work/motor-speed.psf" 3
run "$work/motor-speed.psf" "$work/motor-speed.log"
tables motor "$work/motor-speed.log" "Motor speed alone, simulated"

# The motor rig: Articula makes it a station, which opens in Simplicial without Articula
[ -x "$articula" ] || paperboat app install articula
paperboat runtime pull omc
paperboat package install modelica-standard-library
if ! ARTICULA="$articula" sh "$root/tools/rig-station.sh" "$work/station" >"$work/station.log" 2>&1; then
  # an Articula from before the board's part doesn't know the Uno in the model
  if grep -q PaperboatHardware "$work/station.log"; then
    echo "skipped: the motor rig and what runs on it. This Articula has no part for the Uno"
    exit 0
  fi
  cat "$work/station.log"
  exit 1
fi
tar -xzf "$work/station/motor-rig-station.tar.gz" -C "$work"
echo "Motor rig, built: the station opens and runs"

# Together: Motor speed as it is, on the rig's station, the model behind the pins (MIL)
if ! at_least 0.18.0 "$simplicial"; then
  echo "skipped: Motor speed on the rig. This Simplicial doesn't join a flow's pins to a station's"
  exit 0
fi
tables run-for "$work/motor-rig-station/motor-speed.psf" "$work/motor-rig-station/mil.psf" 3
run "$work/motor-rig-station/mil.psf" "$work/mil.log"
tables motor "$work/mil.log" "Motor speed on the rig, the model behind the pins (MIL)" motor-rig
