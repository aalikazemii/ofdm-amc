#!/usr/bin/env bash
# mutation_test.sh -- deliberately break one line at a time and check that the test suite notices.
# Each mutant: apply one edit, rebuild the release preset, run ctest, expect >= 1 failing test,
# then restore the file with git. A mutant whose pattern is not found is reported as SKIP.
# Usage (from any directory, with a clean working tree):  bash scripts/phase1/mutation_test.sh
set -uo pipefail
cd "$(dirname "$0")/../.." || exit 2

if ! git diff --quiet || ! git diff --cached --quiet; then
  echo "Working tree has uncommitted changes; commit or stash them first." >&2; exit 2
fi
cmake --preset release >/dev/null || { echo "configure failed" >&2; exit 2; }

killed=0; survived=0; skipped=0
restore() { git checkout -- "$1"; }

mutant() {   # mutant <id> <file> <perl substitution> <what it breaks>
  local id="$1" file="$2" expr="$3" what="$4"
  if [[ ! -f "$file" ]]; then echo "SKIP     $id  ($file not found)"; skipped=$((skipped+1)); return; fi
  perl -0pi -e "$expr" "$file"
  if git diff --quiet -- "$file"; then
    echo "SKIP     $id  pattern not found in $file -> apply by hand: $what"; skipped=$((skipped+1)); return
  fi
  if ! cmake --build --preset release >/tmp/mut_build.log 2>&1; then
    echo "KILLED   $id  (does not compile) -- $what"; killed=$((killed+1)); restore "$file"; return
  fi
  ctest --preset release >/tmp/mut_test.log 2>&1
  local failed
  failed=$(grep -oE "[0-9]+ tests failed" /tmp/mut_test.log | grep -oE "^[0-9]+" || echo 0)
  if [[ "${failed:-0}" -gt 0 ]]; then
    local names
    names=$(grep -E "Test +#[0-9]+: " /tmp/mut_test.log | grep -v "Passed" | sed -E 's/.*Test +#[0-9]+: ([^ ]+).*/\1/' | head -4 | tr '\n' ' ')
    echo "KILLED   $id  $failed failing test(s): $names-- $what"; killed=$((killed+1))
  else
    echo "SURVIVED $id  no test failed -- $what   <-- tests do not catch this"; survived=$((survived+1))
  fi
  restore "$file"
}

mutant M1 src/dsp/pocketfft_engine.cpp 's{1\.0\s*/\s*std::sqrt\(\s*static_cast<double>}{2.0 / std::sqrt(static_cast<double>}g' \
  "FFT scale 1/sqrt(N) changed to 2/sqrt(N) (C2, unitary DFT)"
mutant M2 src/phy/frame_layout.cpp 's{\[\s*i\s*\+\s*5\s*\]}{[i + 4]}g' \
  "PN9 feedback tap s[i+5] changed to s[i+4] (PN-1)"
mutant M3 src/channel/pdp.cpp 's{(?:std::lround|conv::roundHalfAway|roundHalfAway)\(}{static_cast<long>(}g' \
  "delay rounding replaced by truncation (CH-1, C9)"
mutant M4 include/ofdm/core/rng.hpp 's{\b(var\w*)\s*/\s*2\.0}{$1}g' \
  "complex noise per component sigma^2 instead of sigma^2/2 (C5)"
mutant M5 include/ofdm/core/rng.hpp 's{static_cast<std::uint32_t>\(streamId\)}{static_cast<std::uint32_t>(streamId + baseSeed)}; s{static_cast<std::uint32_t>\(baseSeed\)\s*,}{0u,}' \
  "seed words changed so that streams can collide (C10)"
mutant M6 src/core/config.cpp 's{\[V10\]}{[V10-disabled]}g' \
  "V10 rule ID text changed (message must start with the rule ID)"
mutant M7 src/phy/frame_layout.cpp 's{std::sqrt\(2\.0\)}{std::sqrt(3.0)}g' \
  "pilot normalisation 1/sqrt(2) changed (PN-2, unit energy C4)"

cmake --build --preset release >/dev/null 2>&1   # leave the build matching the restored sources
echo
echo "killed $killed, survived $survived, skipped $skipped"
git diff --quiet && echo "working tree restored (clean)" || echo "WARNING: working tree not clean"
[[ $survived -eq 0 ]]
