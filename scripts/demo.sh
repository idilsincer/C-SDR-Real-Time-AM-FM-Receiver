#!/bin/sh
# Hardware-free demo: synthesize RF, receive it, and record the demodulated
# audio to WAV files. Run from the repository root after building:
#
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j
#   ./scripts/demo.sh
#
# With an RTL-SDR attached, try:
#   ./build/sdr-receiver --source rtl --list
#   ./build/sdr-receiver --source rtl --freq 100.1 --mode fm --play --spectrum
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
BIN="$ROOT/build/sdr-receiver"
OUT="${1:-$ROOT/build/demo}"

if [ ! -x "$BIN" ]; then
    echo "error: $BIN not found; build the project first" >&2
    exit 1
fi

mkdir -p "$OUT"

echo "== FM: 1 kHz tone at 75 kHz deviation, 200 kHz channel =="
"$BIN" --source synthetic --mode fm --duration 3 --wav "$OUT/demo_fm.wav" --spectrum

echo "== AM: 1 kHz tone at 50% depth, 10 kHz channel =="
"$BIN" --source synthetic --mode am --duration 3 --wav "$OUT/demo_am.wav" --spectrum

echo
echo "Recorded:"
ls -l "$OUT"/demo_*.wav
