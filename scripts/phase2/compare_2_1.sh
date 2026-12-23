#!/usr/bin/env bash
# Compare the C++ and the Python version of activity 2.1 (bit source, packets, CRC-16).
#
#   scripts/phase2/compare_2_1.sh              build with preset "release", then compare
#   scripts/phase2/compare_2_1.sh debug        use another preset
#   DUMP=path/to/dump_2_1 scripts/phase2/compare_2_1.sh     compare an existing program, no build
#
# Exit code: 0 = everything agrees, 1 = a difference was found, 2 = the comparison could not run.
# The script deletes nothing. It only overwrites its own files in results/compare_2_1/.
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

PRESET="${1:-release}"
GOLDEN="tests/golden/crc.json"
OUT="results/compare_2_1"
DUMP="${DUMP:-}"
stop() { echo "ERROR: $*" >&2; exit 2; }

mkdir -p "$OUT" || stop "cannot create $OUT"
: > "$OUT/python.txt"
: > "$OUT/cpp.txt"

echo "[1/3] Python reference"
PYTHONPATH=python PYTHONDONTWRITEBYTECODE=1 python3 -m ofdmlab.phase2.golden_2_1 \
    --json "$OUT/crc.json" --text "$OUT/python.txt" || stop "the Python reference failed"
[ -f "$GOLDEN" ] || stop "$GOLDEN is missing"
cmp -s "$OUT/crc.json" "$GOLDEN" || stop "$GOLDEN does not match the Python code; one of them was changed"

echo "[2/3] C++ program"
if [ -z "$DUMP" ]; then
    { cmake --preset "$PRESET" && cmake --build --preset "$PRESET" --target dump_2_1; } \
        > "$OUT/build_log.txt" 2>&1 || { tail -n 20 "$OUT/build_log.txt"; stop "the build failed"; }
    DUMP="build/$PRESET/dump_2_1"
fi
[ -x "$DUMP" ] || stop "$DUMP was not found"
"$DUMP" "$GOLDEN" > "$OUT/cpp.txt" || stop "dump_2_1 ended with an error"

echo "[3/3] Comparison"
printf '\n%-26s %8s %8s %8s   %s\n' "Block" "Python" "C++" "Differ" "Result"
bad=0
row() {
    local a b d r=OK
    a=$(grep -c "^$1 " "$OUT/python.txt")
    b=$(grep -c "^$1 " "$OUT/cpp.txt")
    d=$(diff <(grep "^$1 " "$OUT/python.txt") <(grep "^$1 " "$OUT/cpp.txt") | grep -c '^[<]')
    if [ "$a" -eq 0 ]; then r="NO DATA"; bad=1
    elif ! cmp -s <(grep "^$1 " "$OUT/python.txt") <(grep "^$1 " "$OUT/cpp.txt"); then r=DIFFERENT; bad=1; fi
    printf '%-26s %8d %8d %8d   %s\n' "$2" "$a" "$b" "$d" "$r"
}
row crc        "CRC-16"
row packets    "Packets and padding"
row frame_crc  "CRC inside the frames"
row frame_bits "Frame bits (64 per line)"
row count      "Error counting"
cmp -s "$OUT/python.txt" "$OUT/cpp.txt" || bad=1

echo
if [ "$bad" -eq 0 ]; then
    echo "ALL BLOCKS AGREE ($(wc -l < "$OUT/python.txt") lines compared)"
    exit 0
fi
echo "DIFFERENCES FOUND. First lines (< Python, > C++):"
diff "$OUT/python.txt" "$OUT/cpp.txt" | head -n 12
echo "Full files: $OUT/python.txt and $OUT/cpp.txt"
exit 1
