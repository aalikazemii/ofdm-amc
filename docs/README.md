# Documentation Index

| Document | Purpose | Revision |
|---|---|---|
| `docs/README.md` | This documentation index | Current |
| `docs/assumptions.md` | Normative assumptions, conventions, SNR axis and Change Log | Design Freeze baseline (Day 5), updated 2026-12-23 |
| `docs/spec/OFDM-AMC-SPEC-001_Implementation_Specification.tex` | Implementation specification, LaTeX source | Rev. 1.3 |
| `docs/spec/OFDM-AMC-SPEC-001_Implementation_Specification.pdf` | Implementation specification, compiled PDF | Rev. 1.3 |
| `docs/plan/phase1/OFDM_Day5_Planning_Package.tex` | Day 5 planning package, 200 h plan, LaTeX source | Rev. 1.0 |
| `docs/plan/phase1/OFDM_Day5_Planning_Package.pdf` | Day 5 planning package, 200 h plan, compiled PDF | Rev. 1.0 |
| `docs/plan/phase1/PHASE1_IMPLEMENTATION_BRIEF.md` | Phase 1 architecture, toolchain, interfaces and acceptance brief | Phase 1 |
| `docs/plan/phase1/PHASE1_GIT_FINALIZE.md` | Phase 1 Git finalization and closeout instructions | Phase 1 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_1_PROMPT.md` | Activity 2.1 task brief: bit source, packets, CRC-16 | Phase 2, WBS 2.1 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_2_PROMPT.md` | Activity 2.2 task brief: Gray-mapped QAM mapper and demapper | Phase 2, WBS 2.2 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_3_PROMPT.md` | Activity 2.3 task brief: OFDM transmitter | Phase 2, WBS 2.3 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_4_PROMPT.md` | Activity 2.4 task brief: OFDM receiver, data extraction and ideal-channel loop-back | Phase 2, WBS 2.4 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_5_PROMPT.md` | Activity 2.5 task brief: AWGN channel, SNR convention and overhead | Phase 2, WBS 2.5 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_6_PROMPT.md` | Activity 2.6 task brief: fading channel (TDL), statistics and noise-free fading loop-back | Phase 2, WBS 2.6 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_7_PROMPT.md` | Activity 2.7 task brief: main loop, Monte Carlo runner, result files and the simulation CLI | Phase 2, WBS 2.7 |
| `docs/plan/phase2/PHASE2_ACTIVITY_2_8_PROMPT.md` | Activity 2.8 task brief: AWGN validation and the DP2 gate | Phase 2, WBS 2.8 |
| `docs/plan/phase2/REPO_CLEANUP_PROMPT.md` | Repository tidy-up task brief | Task (2026-12-23) |
| `docs/reports/OFDM_Phase1_Completion_Report_Rev2.tex` | Phase 1 completion report, LaTeX source | Rev. 2.0 |
| `docs/reports/OFDM_Phase1_Completion_Report_Rev2.pdf` | Phase 1 completion report, compiled PDF | Rev. 2.0 |
| `docs/archive/phase1/phase1_completion.tex` | Superseded Phase 1 completion report, LaTeX source | Rev. 1.0 (archived) |
| `docs/archive/phase1/phase1_completion_standalone.tex` | Superseded standalone LaTeX wrapper | Rev. 1.0 (archived) |
| `docs/archive/phase1/phase1_completion_standalone.pdf` | Superseded Phase 1 completion report, compiled PDF | Rev. 1.0 (archived) |
| `docs/archive/phase1/PHASE1_DOCUMENTATION.md` | Consolidated Phase 1 implementation and verification record | Phase 1 (archived) |
| `docs/archive/phase1/PHASE1_CLOSEOUT_REPORT.md` | Phase 1 closeout report (M1 / Design Freeze) | 2026-12-16 (archived) |
| `docs/archive/phase1/PROJECT_FILES.md` | Repository file inventory | Phase 1 (archived) |
| `docs/archive/phase1/signal_flow.py` | Exploratory Phase 1 signal-flow visualization script | Archived |
| `docs/archive/phase2/PHASE2_PLAN.md` | Superseded draft Phase 2 implementation plan | Draft (superseded, archived) |
| `docs/learn/00_README.md`–`docs/learn/10_exercises.md` | Study guide to the Phase 1 codebase | Phase 1 |
| `docs/learn/examples/` | Standalone C++ examples accompanying the study guide | Phase 1 |

## Old and new paths

| Old path | New path |
|---|---|
| `python/ofdmlab/awgn_gate.py`, `plot_awgn.py`, `golden_2_1.py`–`golden_2_7.py` | `python/ofdmlab/phase2/` (same filenames) |
| `scripts/compare_2_1.sh`–`compare_2_7.sh`, `run_awgn.sh`, `dp2_gate.sh` | `scripts/phase2/` (same filenames) |
| `scripts/verify_phase1.py`, `mutation_test.sh` | `scripts/phase1/` (same filenames) |
| `tests/tools/dump_2_1.cpp`–`dump_2_6.cpp` | `tests/tools/phase2/` (same filenames) |
| `docs/plan/OFDM_Day5_Planning_Package.{tex,pdf}`, `PHASE1_IMPLEMENTATION_BRIEF.md`, `PHASE1_GIT_FINALIZE.md` | `docs/plan/phase1/` (same filenames) |
| `docs/plan/PHASE2_ACTIVITY_2_1_PROMPT.md`–`PHASE2_ACTIVITY_2_8_PROMPT.md`, `REPO_CLEANUP_PROMPT.md` | `docs/plan/phase2/` (same filenames) |
| `docs/PROJECT_FILES.md` | `docs/archive/phase1/PROJECT_FILES.md` |
| `docs/PHASE1_DOCUMENTATION.md` | `docs/archive/phase1/PHASE1_DOCUMENTATION.md` |
| `docs/PHASE1_CLOSEOUT_REPORT.md` | `docs/archive/phase1/PHASE1_CLOSEOUT_REPORT.md` |
| `visualize_verify/signal_flow.py` | `docs/archive/phase1/signal_flow.py` |
| `docs/PHASE2_PLAN.md` | `docs/archive/phase2/PHASE2_PLAN.md` |
