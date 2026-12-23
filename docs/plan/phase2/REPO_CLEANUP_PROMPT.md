# Task: tidy the repository by phase

Only files move and paths change. The behaviour of the simulator, the tests, the golden data and the checks stays the same.

## 1. Rules

- Work on a new branch `chore/tidy-layout`, created from `main`.
- **Work in two steps. Stop after Step A and wait for my approval.**
- Move tracked files with `git mv`. Stage explicit paths; never use `git add -A` or `git add .`.
- Delete nothing without my explicit approval for that file.
- Do not push, merge, rebase, amend, or move a tag.
- Do not change: `include/`, `src/`, the content of `tests/golden/` and `configs/`, test code, numerical limits, or the evidence in `docs/reports/dp2/`.
- Do not touch `docs/reports/OFDM_Weekly_Report_1.*`, even if it is untracked.
- If the working tree has other uncommitted changes, stop and show them.

## 2. Target layout

```text
python/
  requirements.txt
  ofdmlab/                 shared model, used by all phases: STAYS
    __init__.py rng.py bit_source.py qam.py ofdm_tx.py ofdm_rx.py
    awgn.py tdl.py simulation.py compare.py
    phase2/                NEW
      __init__.py          one docstring line
      golden_2_1.py ... golden_2_7.py  awgn_gate.py  plot_awgn.py
scripts/
  check_all.sh             STAYS (used by every phase)
  phase1/                  scripts used only for Phase 1
  phase2/
    compare_2_1.sh ... compare_2_7.sh  run_awgn.sh  dp2_gate.sh
tests/
  tools/phase2/            dump_2_1.cpp ... dump_2_6.cpp
docs/
  README.md assumptions.md STAY
  plan/phase1/  plan/phase2/
  spec/  reports/  learn/  archive/     STAY
```

- The model files stay in `python/ofdmlab/` because Phase 3 uses them too.
- `tests/golden/` and the unit tests stay. They are sorted by block, not by phase.
- `scripts/phase1/`: candidates are `verify_phase1.py`, `mutation_test.sh` and `validate_tests.py`. Move one only if neither `check_all.sh`, nor the CI, nor CMake, nor a later activity uses it. Otherwise it stays in `scripts/`.
- This prompt goes to `docs/plan/phase2/`.

## 3. Step A: inventory (change nothing)

1. Run `git status --short`, `git ls-files`, and `git status --short --ignored`.
2. For every file that moves, search for its path and name in all tracked files, including `.github/`, `CMakeLists.txt`, `cmake/`, `CMakePresets.json`, `.gitignore`, scripts, Python and Markdown.
3. Show me three tables:
   - **Move:** old path, new path, files that refer to it.
   - **Possible leftovers:** duplicates, old versions, temporary files, LaTeX by-products (`.aux`, `.log`, `.out`), files that nothing uses. For each: tracked or not, size, reason, and your proposal (keep, archive, delete, ignore).
   - **Before publishing:** tracked files over 5 MB, and any file that looks like a password, key or token, also in the history. Give the path only, never the content.
4. **Stop. Wait for my approval.**

## 4. Step B: after my approval

### Python
In `phase2/*.py`:
- Imports of shared modules get two dots: `from .rng import` becomes `from ..rng import`. The same applies to `bit_source`, `qam`, `ofdm_tx`, `ofdm_rx`, `awgn`, `tdl`, `simulation`, `compare`.
- Imports between moved files keep one dot: `from .golden_2_3 import`, `from .awgn_gate import`.
- Module names in usage texts become `ofdmlab.phase2.<name>`.

### Scripts
- In moved shell scripts, `cd "$(dirname "$0")/.."` becomes `cd "$(dirname "$0")/../.."`. Make the equivalent change in moved Python scripts that find the repository root from their own path.
- `python3 -m ofdmlab.golden_2_x`, `awgn_gate` and `plot_awgn` become `ofdmlab.phase2.<name>`. `ofdmlab.compare` does not change.
- Calls such as `scripts/compare_2_2.sh` inside `dp2_gate.sh` become `scripts/phase2/compare_2_2.sh`. `scripts/check_all.sh` does not change.
- Keep the executable bits.

### CMake and CI
- Change only the source paths of `dump_2_1` ... `dump_2_6`. The target names and output folders stay.
- Update the CI if it uses a moved path.

### Documents
- Update links and commands in `README.md` and `docs/README.md`.
- Do **not** rewrite old prompts and reports: they describe the state at their time. Instead, add a short table "Old and new paths" to `docs/README.md`.
- Add missing entries to `.gitignore`: `__pycache__/`, `*.aux`, `*.log`, `*.out`, `*.toc`, `*.synctex.gz`. First check with `git ls-files` that no tracked file matches.

## 5. Checks (all must pass)

```bash
scripts/check_all.sh
for i in 1 2 3 4 5 6 7; do scripts/phase2/compare_2_$i.sh || echo "FAILED: 2.$i"; done
scripts/phase2/run_awgn.sh
git diff --stat main -- include src tests/golden configs docs/reports/dp2
git diff main --summary | grep -E "delete mode|mode change"
```

Expected: 208 tests in each of the five presets without warnings; seven comparisons agree; the AWGN check passes; the last two commands print nothing, apart from deletions that I approved.

Also search for old paths (`git grep`) and explain every remaining hit.

## 6. Commits

1. `refactor: move phase 2 Python and scripts into phase folders` (moves and path changes together, so that this commit works alone)
2. `docs: sort plans by phase and update paths`
3. `chore: remove leftovers and extend .gitignore` (only what I approved; omit if empty)

## 7. Report

Give the list of moves, the output of the checks, the remaining old paths, `git log --oneline main..HEAD` and `git status --short`. Do not merge.
