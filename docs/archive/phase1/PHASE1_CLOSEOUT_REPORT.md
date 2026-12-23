# Phase 1 Closeout Report (M1 / Design Freeze)

**Date:** 2026-12-16
**Scope:** Closeout tasks T1–T8 from `PHASE1_CLOSEOUT.md` for the Phase 1 implementation
**Result:** All tasks complete; DP1 and DP2 passed; milestone M1 tagged `v0.1-plan`
**Tag target:** commit `fbb221f18fe00898c1a17cb7e74dd47944279a86`

---

## 1. Summary

| Task | Topic | Status |
|---|---|---|
| T1 | Clang build and `-Wsign-conversion` parity | complete — all 5 presets pass with 0 warnings |
| T2 | CLI tests checking exit code and output | complete — 11 CLI tests via `RunAndCheck.cmake` |
| T3 | `URL_HASH` on all FetchContent tarballs | complete — 4 SHA256 hashes pinned |
| T4 | Replace `docs/assumptions.md` | complete — exact closeout baseline text |
| T5 | Documentation cleanup and errata | complete — inventory 106 lines; stale references removed |
| T6 | Clean-clone verification | complete — `ALL GREEN`, 0 warnings, 77/77 per preset |
| T7 | Commits and annotated tag `v0.1-plan` | complete — 10 Conventional Commits; annotated tag created |
| T8 | Closeout report | this document |

No frozen header signature, convention C1–C10, validation rule V1–V14, golden value, test
tolerance, or Phase 1 test assertion was changed. No Phase 2/3 algorithm was implemented.

---

## 2. Changes by task

### T1 — Clang build and sign-conversion parity

- Added `-Wsign-conversion` to the `ofdm_warnings` INTERFACE target in `CMakeLists.txt`
  (GCC parity with Clang's `-Wconversion`). No source edits were required; all existing code
  compiled cleanly.
- Added `clang-release` and `clang-asan` configure, build and test presets to
  `CMakePresets.json`, each inheriting the GCC preset and setting `CMAKE_CXX_COMPILER=clang++`
  with its own `binaryDir` under `build/${presetName}`.
- Updated `scripts/check_all.sh` to run `debug`, `release`, `asan` and `clang-release` as
  mandatory presets, then attempt `clang-asan` and print a skip reason if configure/build fails.
  Every preset is configured with `-DOFDM_WARNINGS_AS_ERRORS=ON`.
- Updated `.github/workflows/ci.yml` so the Clang matrix job uses `--preset clang-release`
  instead of setting `CXX`; all matrix jobs still configure with `-DOFDM_WARNINGS_AS_ERRORS=ON`.
- Local environment note: `sudo` was unavailable, so Clang 18.1.3 was installed without root by
  extracting Ubuntu `clang-18` packages under `~/.local/llvm-18` and symlinking into
  `~/.local/bin`. CI installs Clang normally through apt.

### T2 — CLI tests that check exit code and output

- Added `cmake/RunAndCheck.cmake`, a generic checker that runs one command with a working
  directory and asserts the exact exit code plus optional stdout/stderr regex or exact golden
  stdout file.
- Deleted `cmake/ExpectRejected.cmake`.
- Added the `ofdm_cli_test` helper in `CMakeLists.txt` and replaced the old five CLI tests and
  all `WILL_FAIL` / `PASS_REGULAR_EXPRESSION` properties with 11 CLI tests:

  | Test | Exit | Output check |
  |---|---|---|
  | `cli_describe_default` | 0 | exact golden `tests/data/describe_default.txt` |
  | `cli_describe_demo` | 0 | exact golden `tests/data/describe_demo.txt` |
  | `cli_validate_default` | 0 | stdout `^OK: default` |
  | `cli_validate_demo` | 0 | stdout `^OK: demo` |
  | `cli_reject_bad_cp` | 1 | stderr `configuration error: \[V10\]` |
  | `cli_reject_unknown_key` | 1 | stderr `unknown key 'ofdm\.n_cp_len'` |
  | `cli_reject_not_json` | 1 | stderr `configuration error` |
  | `cli_usage_no_args` | 2 | stderr `--config` |
  | `cli_usage_missing_file` | 2 | exit code only |
  | `cli_usage_exclusive` | 2 | exit code only |
  | `cli_help` | 0 | stdout `--config` |

- Created `tests/data/describe_default.txt` verbatim from brief §9.3 (12 lines with trailing
  newline) and verified it matches exactly.
- Generated `tests/data/describe_demo.txt` and checked every number against the T2.4 demo table:
  all fields matched (N/K/N_CP/D_f = 64/52/16/4; F_s = 0.960 MHz; T_s = 1041.67 ns;
  T_u/T_CP/T_sym = 66.67/16.67/83.33 us; T_frame = 1.1667 ms; counts 13/39/12, 546 data RE;
  eta = 0.6000; channel EXP, L-1 = 4, rho = 0.9353; QPSK 1092/1/52/0.878/1.125;
  16-QAM 2184/2/104/1.755/2.251; 64-QAM 3276/3/156/2.633/3.376).
- `RunAndCheck.cmake` resolves a relative `STDOUT_FILE` against `WORKDIR` before `file(READ)`,
  because `cmake -P` executes in the build directory while the CLI runs in the source directory.
- Checker self-test: temporarily changing `cli_reject_bad_cp` from `EXIT 1` to `EXIT 0` made the
  test fail with `exit code '1', expected '0'`; the change was reverted.

### T3 — Pinned tarball hashes

Added `URL_HASH SHA256=...` to all four `FetchContent_Declare` calls in
`cmake/Dependencies.cmake`, alongside `DOWNLOAD_EXTRACT_TIMESTAMP TRUE`:

| Dependency | SHA256 |
|---|---|
| nlohmann/json `v3.11.3` | `0d8ef5af7f9794e3263480193c491549b2ba6cc74bb018906202ada498a79406` |
| PocketFFT `2b80f5e8f323e5c5f5aa8f4f579265d9c364728d` | `32c7add122bd69bfa6d748e324a6fd4c011742c2b79cc07cb7ac27c3d8ae2e16` |
| CLI11 `v2.4.2` | `f2d893a65c3b1324c50d4e682c0cdc021dd0477ae2c048544f39eed6654b699a` |
| GoogleTest `v1.15.2` | `7b42b4d6ed48810c5362c265a17faebe90dc2373c885e5216439d37927f02926` |

Added a SHA256 column to `THIRD_PARTY.md`. A fresh configure/build with the hashes enabled
completed with no CMP0135 or `DOWNLOAD_EXTRACT_TIMESTAMP` policy warning.

### T4 — `docs/assumptions.md`

Replaced the file with the closeout baseline text exactly: conventions C1–C10, SNR axis
(Es/N0 vs Eb/N0, overhead associated with eta only), frame layout, overhead, channel (3GPP
EPA/EVA/ETU delays and d_max = 2/10/19, ETU rejected by default under V10, Doppler correlations,
demo EXP), link-adaptation defaults, modelling assumptions A-01..A-13, and the change log.
`grep -c "^- C[0-9]" docs/assumptions.md` returns `10`.

### T5 — Documentation cleanup

- `docs/PHASE1_DOCUMENTATION.md`:
  - Status updated with the real GCC/Clang results, all five presets, and the new test count
    (77 = 66 GoogleTest-discovered tests + 11 CLI tests).
  - §3.1 and §8.8 describe `RunAndCheck.cmake` and all 11 CLI tests; `ExpectRejected.cmake`
    references removed.
  - §8.9 updated: fix 2 now explains the `Workspace` span accessors are non-const member
    functions; fix 4 notes relative golden path resolution; verification table has final
    results.
  - Added §11 errata table E1–E7.
- `docs/PROJECT_FILES.md` rewritten as an inventory only: repository tree and one concise
  line per tracked file (106 lines, under the 120-line target); stale descriptions and old
  references removed.
- `docs/PHASE2_PLAN.md` received the exact "SUPERSEDED DRAFT. Do not implement." banner at the
  top; nothing else changed.
- `README.md`: status now reads **"Phase 1 complete: Design Freeze (v0.1-plan)"**; added preset
  table including `clang-release` and `clang-asan`; removed stale `ExpectRejected.cmake` and
  `71/71` references; updated verification summary and directory table.
- `grep -rn "ExpectRejected\|71/71" docs README.md` returns no lines.

### T6 — Clean-clone verification

- Original repository: `git status --porcelain` empty; `build/` and `results/` ignored by
  `.gitignore`; no tracked file over 1 MB.
- Cloned with `git clone --no-local . /tmp/ofdm-verify` and ran `scripts/check_all.sh` from the
  clone with `-DOFDM_WARNINGS_AS_ERRORS=ON`.
- Clone log: `/tmp/ofdm-verify.log`.
- Result: exit code 0, `ALL GREEN`, `warning:` lines = 0, and `100% tests passed, 0 tests failed
  out of 77` for each of the five presets (fresh dependency downloads verified by SHA256).

### T7 — Commits and tag

Ten Phase 1 commits were created from an empty repository following the brief §12 sequence:

| Commit | Message |
|---|---|
| `d539669` | build: CMake skeleton, presets, pinned dependencies |
| `b1f7a39` | feat(core): types, conventions, deterministic Rng |
| `a2e737a` | feat(dsp): PocketFFT engine with unitary scaling (DP1) |
| `4a8b03d` | feat(core): SimConfig schema, validation V1-V14, derived quantities |
| `f01320e` | feat(phy): FrameLayout and PN9 pilots |
| `40629cd` | feat(channel): 3GPP PDP tables and portable J0 |
| `3a64aa8` | feat: frozen interfaces, Workspace, LinkSimulator DI constructor |
| `35737d6` | feat(cli): ofdm_sim --describe/--validate-only |
| `9cfbe8b` | test: unit and CLI tests for Phase 1 |
| `fbb221f` | docs: assumptions, README, THIRD_PARTY; ci: GitHub Actions |

Created annotated tag after T6 passed:

```text
v0.1-plan  M1 Design Freeze: DP1 (PocketFFT, JSON config) and DP2 (frozen interfaces) passed
```

The tag points to commit `fbb221f18fe00898c1a17cb7e74dd47944279a86` and was not pushed.

---

## 3. Verification results (T8)

**Toolchain:** GCC 13.3.0 (`g++ (Ubuntu 13.3.0-6ubuntu2~24.04.2)`), Clang 18.1.3
(`Ubuntu clang version 18.1.3 (1ubuntu1)`), CMake 3.28.3, Ninja 1.12.1, Ubuntu 24.04.5 LTS.

| Preset | Warnings with `-Werror` | Tests passed |
|---|---|---|
| `debug` (GCC) | 0 | 77/77 |
| `release` (GCC) | 0 | 77/77 |
| `asan` (GCC, ASan + UBSan) | 0 | 77/77, no sanitizer findings |
| `clang-release` (Clang) | 0 | 77/77 |
| `clang-asan` (Clang, ASan + UBSan) | 0 | 77/77, no sanitizer findings |

CLI behavior verified:

| Check | Result |
|---|---|
| `ofdm_sim --config configs/default.json --describe` | exit 0, exact match to brief §9.3 |
| `ofdm_sim --config configs/demo.json --describe` | exit 0, all T2.4 demo fields match |
| `ofdm_sim --config configs/default.json --validate-only` | exit 0, prints `OK: default` |
| `ofdm_sim --config tests/data/bad_cp_etu.json --validate-only` | exit 1, stderr contains `[V10]` |
| `ofdm_sim` with no arguments | exit 2, stderr contains `--config` |
| `ofdm_sim --config configs/default.json --describe --validate-only` | exit 2 |

### Deviations / errata (documented in `docs/PHASE1_DOCUMENTATION.md` §11)

| # | Brief said | Implemented | Reason |
|---|---|---|---|
| E1 | CMake ≥ 3.24 | CMake ≥ 3.25 | `CMakePresets.json` version 6 requires 3.25 |
| E2 | `cli_reject_bad_cp` with `WILL_FAIL` + `PASS_REGULAR_EXPRESSION` | `RunAndCheck.cmake` | CTest inverts regex pass under `WILL_FAIL` |
| E3 | `cli_describe_default`: exit 0 + regex | exact golden-file comparison + exit code | `PASS_REGULAR_EXPRESSION` ignores exit code |
| E4 | §0.3 "Seventeen headers" | 20 headers | brief §5 defines 20; table miscounted |
| E5 | warnings flag list | `-Wsign-conversion` added | GCC parity with Clang `-Wconversion` |
| E6 | git FetchContent | pinned archive tarballs + `URL_HASH SHA256` | network reliability; integrity pinned |
| E7 | T2.1 checker reads relative `STDOUT_FILE` directly | resolved against `WORKDIR` | `cmake -P` runs in the build directory |

No blocking deviations or stops. Phase 2 work has not started; `LinkSimulator::runPoint` remains
declared only, and `docs/PHASE2_PLAN.md` remains superseded pending
`PHASE2_IMPLEMENTATION_BRIEF.md`.
