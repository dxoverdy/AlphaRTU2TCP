#!/bin/sh
# Builds the panel simulator from the REAL src/Ui.cpp, runs the tour, and renders
# docs/panel/*.png and docs/panel/tour.gif.  Usage: tools/panel-sim/build.sh
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
OUT="$HERE/build"
mkdir -p "$OUT"
rm -f "$OUT"/frames/*.pgm

c++ -std=c++17 -O1 -Wall -Wextra \
	-I"$HERE/shim" -I"$HERE/sim" -I"$ROOT/src" -I"$ROOT/include" \
	"$ROOT/src/Ui.cpp" "$ROOT/src/AlphaText.cpp" "$ROOT/src/Settings.cpp" "$ROOT/src/TimeZones.cpp" "$ROOT/src/Scaling.cpp" \
	"$HERE/sim/Gfx.cpp" "$HERE/sim/Stubs.cpp" "$HERE/sim/main.cpp" \
	-o "$OUT/panel-sim"

"$OUT/panel-sim" "$OUT/frames"

PY="${PYTHON:-python3}"
"$PY" "$HERE/render.py" "$OUT/frames" "$ROOT/docs/panel"
