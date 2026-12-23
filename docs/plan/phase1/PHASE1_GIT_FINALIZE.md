# Phase 1: put everything into Git and close the phase

**Repository:** `~/fara/ofdm-amc` (WSL Ubuntu 24.04)
**Goal:** every Phase 1 file (code, tests, scripts, documents) is committed, the working tree is clean, all checks pass on a fresh clone, and the final state has a tag.
**Type of work:** Git housekeeping only. Write no new simulator code and do not start Phase 2.

---

## 1. Rules

1. **Do not move or delete the tag `v0.1-plan`.** It marks the Design Freeze (commit `fbb221f`). New commits go on top of it.
2. **Do not rewrite history:** no `rebase`, `commit --amend` on existing commits, `reset --hard`, `push --force`, `git clean` or `git stash drop`.
3. **Do not use `git add -A` or `git add .`.** Add files by name or by folder, after you have looked at them.
4. **Do not change the 20 frozen headers** in `include/ofdm/`, the tests, the tolerances or the reference values.
5. **Do not delete any untracked file.** If a file does not belong in Git, leave it in place and list it in the report.
6. Use the Git name and e-mail that are already configured. Use the real date; do not backdate commits.
7. If something in this file does not match what you find, stop at that point and report it. Do not guess.

---

## 2. Files the owner provides

The owner copies these files into `_inbox/` in the repository root before you start:

| File in `_inbox/` | Destination |
|---|---|
| `OFDM-AMC-SPEC-001_Implementation_Specification.tex` and `.pdf` (Rev. 1.3) | `docs/spec/` |
| `OFDM_Phase1_Completion_Report_Rev2.tex` and `.pdf` (Rev. 2.0) | `docs/reports/` |
| `PHASE1_GIT_FINALIZE.md` (this file) | `docs/plan/` |

If the repository already has another folder for the specification, use that folder and say so in the report. If a file is missing from `_inbox/`, continue with the others and report it.

**Older versions** of the specification or the report: move them to `docs/archive/` (`git mv` if tracked, `mv` if not) and commit them there. Do not delete them.

---

## 3. Step 1: look before changing anything

Run these commands and keep the output for the report:

```bash
cd ~/fara/ofdm-amc
git status --short --branch
git log --oneline --decorate -15
git describe --tags
git remote -v
git stash list
git ls-files --others --exclude-standard          # untracked files
git status --short --ignored | grep '^!!'         # ignored files
git diff --stat                                   # changed but not staged
git diff --cached --stat                          # staged but not committed
git diff --stat v0.1-plan -- include/ofdm         # must print nothing
```

Decide from the result:

- **The last command prints something:** a frozen header has changed. Stop and show the difference to the owner.
- **Tracked source or test files are modified:** show the difference in the report. If the change is a real Phase 1 fix and all tests pass, commit it separately (commit 2 below). If its purpose is unclear, stop and ask.
- **Ignored files:** check that no source file, test, configuration or document is ignored by mistake.

Files known to be untracked at the last check (the list may have changed):

```
docs/learn/
docs/plan/
docs/reports/
scripts/mutation_test.sh
scripts/validate_tests.py
visualize_verify/
```

---

## 4. Step 2: decide what belongs in Git

| Put into Git | Keep out of Git |
|---|---|
| source, headers, tests, `tests/data/` | `build/`, compiler output |
| `configs/`, `cmake/`, `CMakeLists.txt`, `CMakePresets.json` | Python environments (`.venv/`), `__pycache__/` |
| `scripts/`, `.github/`, `.clang-format`, `.gitignore`, `THIRD_PARTY.md`, `README.md` | LaTeX by-products (`.aux`, `.log`, `.toc`, `.out`, ...) |
| documents: `.md`, `.tex`, and the final `.pdf` files | logs, simulation results, editor folders, `*:Zone.Identifier` |

**Check every untracked file before adding it:**

```bash
# files larger than 5 MB
git ls-files -z --others --exclude-standard | xargs -0 -r du -k | awk '$1 > 5120'
# possible passwords, keys or tokens (prints file names only)
git ls-files -z --others --exclude-standard | \
  xargs -0 -r grep -IlEi 'password|passwd|secret|api[_-]?key|token|BEGIN [A-Z ]*PRIVATE KEY'
```

Open every file that the second command lists. A normal use of the word is fine. A real secret must not be committed; report the file name without its content. Ask the owner before adding a file above 5 MB.

**Two items need a closer look, because the plan does not describe them:**

- `scripts/validate_tests.py`: read it. Add it if it runs and belongs to the Phase 1 checks.
- `visualize_verify/`: add its scripts and documentation. Leave out generated images and data, unless a document uses them.

For each of the two, write one sentence in the report: what it does, and whether it was added.

**Extend `.gitignore`** with the lines that are missing (do not remove existing lines):

```gitignore
# build and results
build/
results/

# Python
.venv/
__pycache__/
*.pyc

# LaTeX by-products
*.aux
*.log
*.toc
*.out
*.fls
*.fdb_latexmk
*.synctex.gz

# editors, operating system, temporary folders
.vscode/
.idea/
.DS_Store
*:Zone.Identifier
_inbox/
```

Then run `git ls-files -ci --exclude-standard`. It lists tracked files that the new rules would ignore, and should print nothing. If it prints a file, narrow the rule; do not remove the file.

---

## 5. Step 3: test before committing

```bash
rm -rf build
set -o pipefail
scripts/check_all.sh 2>&1 | tee /tmp/check.log
grep -c "warning:" /tmp/check.log          # must print 0
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 ctest --preset asan --output-on-failure
```

Expected: `ALL GREEN`, 77 of 77 tests in all five presets, no warnings. If anything fails, stop and report it. Do not change a test to make it pass.

---

## 6. Step 4: documents

1. Move the files from `_inbox/` to their destinations (Section 2).
2. Create `docs/README.md`: a short index with one table (document, purpose, revision). List only files that exist.
3. Check that the main `README.md` contains the following, and add only what is missing:
   - one paragraph about the project;
   - how to build, test and run it (`check_all.sh`, `--describe`);
   - the current state: *Phase 1 is complete; the simulation itself follows in Phase 2*;
   - a link to `docs/README.md`.
4. In the Change Log of `docs/assumptions.md`, add one entry with today's date: specification Rev. 1.3 and Phase 1 report Rev. 2.0 added; no change to interfaces, parameters or equations.

Do not edit the text of the specification or of the report.

---

## 7. Step 5: commits

Make small commits in this order. Skip a commit if it has no files.

| # | Content | Message |
|---|---|---|
| 1 | `.gitignore` | `chore: ignore build, LaTeX and Python by-products` |
| 2 | source or test fixes found in Step 1 | `fix: <what was fixed>` |
| 3 | `scripts/` | `test: add Phase 1 verification scripts` |
| 4 | `visualize_verify/` | `test: add visual verification scripts` |
| 5 | specification and older versions | `docs: add implementation specification Rev. 1.3` |
| 6 | `docs/plan/` | `docs: add planning package and implementation briefs` |
| 7 | `docs/reports/` | `docs: add Phase 1 completion report Rev. 2.0` |
| 8 | `docs/learn/` | `docs: add learning notes` |
| 9 | `README.md`, `docs/README.md`, Change Log | `docs: update README, index and Change Log for Phase 1` |

Shell scripts must be executable in Git:

```bash
git add scripts/mutation_test.sh
git update-index --chmod=+x scripts/mutation_test.sh
```

Before every commit, read `git diff --cached --stat` and check that it contains only the intended files.

---

## 8. Step 6: check the committed state

**a) The working tree is clean**

```bash
git status --short          # only files that you left out on purpose, or nothing
git diff --stat v0.1-plan -- include/ofdm      # must still print nothing
```

**b) A fresh clone works.** This proves that no needed file is missing from Git:

```bash
CLONE=$(mktemp -d)
git clone --no-local . "$CLONE/ofdm-amc"
( cd "$CLONE/ofdm-amc" && scripts/check_all.sh )      # must end with ALL GREEN
```

**c) Independent check and deliberate errors**

```bash
python3 scripts/verify_phase1.py --brief docs/plan/PHASE1_IMPLEMENTATION_BRIEF.md \
        --repo . --sim build/release/ofdm_sim
bash scripts/mutation_test.sh
git status --short          # mutation_test.sh must have restored every file
```

Expected: 20 of 20 headers agree, all values agree, 7 errors caught, 0 survived, 0 skipped. If the brief is stored under another path, adjust `--brief`. Put the complete output of `verify_phase1.py` into the report; the owner needs it.

---

## 9. Step 7: tag

Only if every check of Step 6 passed:

```bash
git tag -a v0.1-phase1 -m "Phase 1 complete: code, tests, scripts and documents"
git describe --tags         # must print v0.1-phase1
```

`v0.1-plan` stays where it is.

---

## 10. Step 8: push (ask first)

Do not push without the owner's approval, and do not create a remote repository yourself.

- **A remote exists:** show the owner the remote URL, whether the repository is public or private (if you can tell), and the list of commits. After approval:

  ```bash
  git push origin HEAD
  git push origin v0.1-plan v0.1-phase1
  ```

  Then check that the CI workflow has started, and report the result of each job. This is its first run. If a job fails, report the log and do not change the code without asking.

- **No remote exists:** tell the owner that a **private** and **empty** GitHub repository is needed, and give him these commands:

  ```bash
  git remote add origin <URL>
  git push -u origin HEAD
  git push origin v0.1-plan v0.1-phase1
  ```

If a push is rejected, stop and report it. Never use `--force`.

---

## 11. Finished when

- [ ] Every Phase 1 file is in Git, or listed in the report with the reason why not
- [ ] No build output, secret, temporary file or LaTeX by-product was committed
- [ ] The 20 frozen headers are identical to `v0.1-plan`
- [ ] All five presets: 77 of 77 tests, no warnings
- [ ] A fresh clone builds and ends with `ALL GREEN`
- [ ] `verify_phase1.py`: everything agrees
- [ ] `mutation_test.sh`: 7 caught, 0 survived, 0 skipped
- [ ] `v0.1-plan` unchanged; `v0.1-phase1` created
- [ ] Pushed after approval, or the push commands were given to the owner

---

## 12. Report to the owner

Write the report in the chat, not as a file in the repository:

1. `git log --oneline v0.1-plan..HEAD`
2. The table of Section 11 with yes or no for each line
3. Files that were left out, with the reason
4. What `validate_tests.py` and `visualize_verify/` do, and whether they were added
5. The complete output of `verify_phase1.py` and the last lines of `mutation_test.sh`
6. Push and CI status
7. Anything unexpected
