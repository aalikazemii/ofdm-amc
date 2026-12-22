#!/usr/bin/env python3
"""Validate the ofdm-amc test suite.

The seven files in tests/ are compiled into a single `unit_tests` binary, and
the CLI tests live in CMakeLists.txt.  That makes it easy to add a test file,
a TEST case or a cli_* entry and forget one of the wiring steps.  This script
checks the invariants that CMake and GoogleTest do not check for you:

  1. every tests/*.cpp is listed in add_executable(unit_tests ...) and exists;
  2. every TEST/TEST_P in the sources is discovered by the built binary;
  3. every discovered test maps back to a TEST/TEST_P declaration;
  4. test names are unique, nothing is DISABLED_ or GTEST_SKIP()ped;
  5. every test is documented in docs/learn/07_tests.md;
  6. every cli_* test has an EXIT code, valid regexes and existing fixtures;
  7. optionally: ctest --preset <preset> passes.

Usage:
    python3 scripts/validate_tests.py                  # static checks
    python3 scripts/validate_tests.py --run            # + ctest
    python3 scripts/validate_tests.py --preset asan --run
    python3 scripts/validate_tests.py --list           # inventory
    python3 scripts/validate_tests.py --json out.json  # machine-readable

Exit status: 0 = no errors (warnings allowed), 1 = at least one error.
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
TESTS_DIR = REPO_ROOT / "tests"
CMAKE_FILE = REPO_ROOT / "CMakeLists.txt"
DOC_FILE = REPO_ROOT / "docs" / "learn" / "07_tests.md"

CLI_KEYS = ("EXIT", "ARGS", "STDOUT_REGEX", "STDERR_REGEX", "STDOUT_FILE")
TEST_RE = re.compile(r"\bTEST(_P|_F)?\s*\(\s*(\w+)\s*,\s*(\w+)\s*\)")
INSTANTIATE_RE = re.compile(r"\bINSTANTIATE_TEST_SUITE_P\s*\(\s*(\w+)\s*,\s*(\w+)")
ADD_TEST_RE = re.compile(r"\badd_test\s*\(\s*NAME\s+(\w+)")


# --------------------------------------------------------------------------- #
# reporting
# --------------------------------------------------------------------------- #
@dataclass
class Finding:
    level: str  # "FAIL" or "WARN"
    check: str
    message: str


class Report:
    def __init__(self) -> None:
        self.findings: list[Finding] = []
        self.counts: dict[str, int] = {}

    def fail(self, check: str, message: str) -> None:
        self.findings.append(Finding("FAIL", check, message))

    def warn(self, check: str, message: str) -> None:
        self.findings.append(Finding("WARN", check, message))

    @property
    def errors(self) -> list[Finding]:
        return [f for f in self.findings if f.level == "FAIL"]

    @property
    def warnings(self) -> list[Finding]:
        return [f for f in self.findings if f.level == "WARN"]

    @property
    def ok(self) -> bool:
        return not self.errors


# --------------------------------------------------------------------------- #
# parsing helpers
# --------------------------------------------------------------------------- #
def strip_cpp_comments(text: str) -> str:
    """Remove // and /* */ comments, keeping strings and line count intact."""
    out: list[str] = []
    i, n, state = 0, len(text), "code"
    while i < n:
        ch = text[i]
        nxt = text[i + 1] if i + 1 < n else ""
        if state == "code":
            if ch == "/" and nxt == "/":
                state, i = "line", i + 2
                continue
            if ch == "/" and nxt == "*":
                state, i = "block", i + 2
                continue
            if ch == '"':
                state = "string"
            out.append(ch)
            i += 1
        elif state == "line":
            if ch == "\n":
                state = "code"
                out.append(ch)
            i += 1
        elif state == "block":
            if ch == "*" and nxt == "/":
                state, i = "code", i + 2
                continue
            if ch == "\n":
                out.append(ch)  # preserve line numbering
            i += 1
        else:  # inside a string literal
            out.append(ch)
            if ch == "\\" and i + 1 < n:
                out.append(text[i + 1])
                i += 2
                continue
            if ch == '"':
                state = "code"
            i += 1
    return "".join(out)


def _balanced(text: str, open_idx: int) -> str:
    """Return the text inside the parentheses starting at open_idx."""
    depth, i, in_str = 0, open_idx, False
    while i < len(text):
        ch = text[i]
        if in_str:
            if ch == "\\":
                i += 2
                continue
            if ch == '"':
                in_str = False
        elif ch == '"':
            in_str = True
        elif ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
            if depth == 0:
                return text[open_idx + 1 : i]
        i += 1
    raise ValueError("unbalanced parentheses")


TOKEN_RE = re.compile(r'"((?:[^"\\]|\\.)*)"|(\S+)')


def _unescape_cmake(s: str) -> str:
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), s)


def _tokens(body: str) -> list[str]:
    out: list[str] = []
    for m in TOKEN_RE.finditer(body):
        out.append(_unescape_cmake(m.group(1)) if m.group(1) is not None else m.group(2))
    return out


@dataclass
class TestDecl:
    file: str
    suite: str
    name: str
    parameterised: bool

    @property
    def full_name(self) -> str:
        return f"{self.suite}.{self.name}"


@dataclass
class CliTest:
    name: str
    line: int
    fields: dict[str, list[str]]

    def value(self, key: str) -> str | None:
        vals = self.fields.get(key)
        return " ".join(vals) if vals else None


# --------------------------------------------------------------------------- #
# loading
# --------------------------------------------------------------------------- #
def load_unit_sources(report: Report) -> list[str]:
    text = CMAKE_FILE.read_text(encoding="utf-8")
    m = re.search(r"add_executable\s*\(\s*unit_tests\b", text)
    if not m:
        report.fail("cmake", "add_executable(unit_tests ...) not found in CMakeLists.txt")
        return []
    body = _balanced(text, text.index("(", m.start()))
    sources = re.findall(r"[\w./-]+\.(?:cpp|cc|cxx)", body)
    if not sources:
        report.fail("cmake", "unit_tests has no source files")
    if "gtest_discover_tests" not in text:
        report.fail("cmake", "gtest_discover_tests(unit_tests) is missing; CTest will see no unit tests")
    for src in sources:
        if not (REPO_ROOT / src).is_file():
            report.fail("cmake", f"unit_tests lists '{src}', but that file does not exist")
    on_disk = sorted(p.name for p in TESTS_DIR.glob("*.cpp"))
    listed = sorted(Path(s).name for s in sources)
    for name in on_disk:
        if name not in listed:
            report.fail("cmake", f"tests/{name} is not compiled into unit_tests (missing from CMakeLists.txt)")
    for name in listed:
        if name not in on_disk:
            report.warn("cmake", f"unit_tests lists tests/{name}, which is not in tests/")
    report.counts["source_files"] = len(sources)
    return sources


def load_test_decls(report: Report, sources: list[str]) -> tuple[list[TestDecl], list[tuple[str, str]]]:
    decls: list[TestDecl] = []
    instantiations: list[tuple[str, str]] = []
    for src in sources:
        path = REPO_ROOT / src
        if not path.is_file():
            continue
        code = strip_cpp_comments(path.read_text(encoding="utf-8"))
        if "TEST(" not in code and "TEST_P(" not in code and "TEST_F(" not in code:
            report.fail("sources", f"{src} contains no TEST/TEST_P cases")
        if "DISABLED_" in code:
            report.fail("sources", f"{src} contains a DISABLED_ test, which CTest will still list but never pass")
        if "GTEST_SKIP" in code:
            report.warn("sources", f"{src} calls GTEST_SKIP(); skipped tests hide regressions")
        for m in TEST_RE.finditer(code):
            kind, suite, name = m.group(1) or "", m.group(2), m.group(3)
            decls.append(TestDecl(src, suite, name, parameterised=kind == "_P"))
        for m in INSTANTIATE_RE.finditer(code):
            instantiations.append((m.group(1), m.group(2)))
    return decls, instantiations


def load_cli_tests(report: Report) -> list[CliTest]:
    text = CMAKE_FILE.read_text(encoding="utf-8")
    tests: list[CliTest] = []
    for m in re.finditer(r"\bofdm_cli_test\s*\(", text):
        body = _balanced(text, m.end() - 1)
        toks = _tokens(body)
        if not toks:
            report.fail("cli", "empty ofdm_cli_test() call")
            continue
        fields: dict[str, list[str]] = {}
        current: str | None = None
        for tok in toks[1:]:
            if tok in CLI_KEYS:
                current = tok
                fields.setdefault(current, [])
            elif current is not None:
                fields[current].append(tok)
            else:
                report.fail("cli", f"{toks[0]}: unexpected token '{tok}' before any keyword")
        line = text.count("\n", 0, m.start()) + 1
        tests.append(CliTest(toks[0], line, fields))
    return tests


def load_gtest_inventory(report: Report, binary: Path) -> dict[str, list[str]]:
    proc = subprocess.run(
        [str(binary), "--gtest_list_tests"],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        timeout=120,
    )
    if proc.returncode != 0:
        report.fail("discovery", f"{binary} --gtest_list_tests failed (exit {proc.returncode})")
        return {}
    suites: dict[str, list[str]] = {}
    current: str | None = None
    for line in proc.stdout.splitlines():
        if not line.strip() or line.startswith("Running main()"):
            continue
        if not line[0].isspace():
            if line.rstrip().endswith("."):
                current = line.strip()[:-1]
                suites.setdefault(current, [])
            continue
        if current is None:
            continue
        name = line.split("#", 1)[0].strip()
        if name:
            suites[current].append(name)
    return suites


# --------------------------------------------------------------------------- #
# checks
# --------------------------------------------------------------------------- #
def check_duplicates(report: Report, decls: list[TestDecl], cli: list[CliTest]) -> None:
    seen: dict[tuple[str, str], str] = {}
    for d in decls:
        key = (d.suite, d.name)
        if key in seen:
            report.fail("naming", f"duplicate test {d.full_name} in {d.file} and {seen[key]}")
        else:
            seen[key] = d.file
    cli_seen: dict[str, str] = {}
    for t in cli:
        if t.name in cli_seen:
            report.fail("naming", f"duplicate CLI test '{t.name}' in CMakeLists.txt")
        cli_seen[t.name] = t.name


def check_parameterised(report: Report, decls: list[TestDecl], instantiations: list[tuple[str, str]]) -> None:
    fixtures = {fixture for _, fixture in instantiations}
    for d in decls:
        if d.parameterised and d.suite not in fixtures:
            report.fail("naming", f"{d.full_name} is a TEST_P but its fixture has no INSTANTIATE_TEST_SUITE_P")
        if not d.parameterised and d.suite in fixtures:
            report.fail("naming", f"{d.full_name} uses fixture {d.suite}, which is instantiated as TEST_P")
    for prefix, fixture in instantiations:
        if not any(d.parameterised and d.suite == fixture for d in decls):
            report.warn("naming", f"INSTANTIATE_TEST_SUITE_P({prefix}, {fixture}) has no matching TEST_P")


def check_discovery(
    report: Report,
    decls: list[TestDecl],
    instantiations: list[tuple[str, str]],
    discovered: dict[str, list[str]],
) -> None:
    param_fixtures = {fixture for _, fixture in instantiations}
    declared_suites = {d.suite for d in decls}
    discovered_suites = {suite.split("/")[-1] for suite in discovered}

    for suite in sorted(declared_suites - discovered_suites):
        report.fail("discovery", f"suite '{suite}' is declared in tests/ but not found in unit_tests")
    for suite in sorted(discovered_suites - declared_suites):
        report.fail("discovery", f"suite '{suite}' exists in unit_tests but has no TEST in tests/")

    for suite, names in discovered.items():
        base = suite.split("/")[-1]
        declared_here = [d for d in decls if d.suite == base]
        if base in param_fixtures:
            stems = {n.rsplit("/", 1)[0] for n in names if "/" in n}
            expected = {d.name for d in declared_here if d.parameterised}
            for stem in sorted(stems - expected):
                report.fail("discovery", f"{suite}.{stem} has no matching TEST_P declaration")
            for name in sorted(expected - stems):
                report.fail("discovery", f"TEST_P {base}.{name} produced no instantiated test")
        else:
            expected = {d.name for d in declared_here if not d.parameterised}
            actual = set(names)
            for name in sorted(expected - actual):
                report.fail("discovery", f"TEST {base}.{name} was not discovered by unit_tests")
            for name in sorted(actual - expected):
                report.fail("discovery", f"discovered test {base}.{name} has no declaration in tests/")

    total = sum(len(v) for v in discovered.values())
    report.counts["unit_tests"] = total
    report.counts["unit_suites"] = len(discovered)


def check_docs(
    report: Report,
    decls: list[TestDecl],
    instantiations: list[tuple[str, str]],
    cli: list[CliTest],
    doc_text: str,
) -> None:
    for d in decls:
        if d.parameterised:
            continue
        if d.full_name not in doc_text:
            report.fail("docs", f"{d.full_name} ({d.file}) is not documented in docs/learn/07_tests.md")
    for prefix, fixture in instantiations:
        if f"{prefix}/{fixture}" not in doc_text:
            report.fail("docs", f"parameterised suite {prefix}/{fixture} is not documented in docs/learn/07_tests.md")
    for t in cli:
        if t.name not in doc_text:
            report.fail("docs", f"CLI test {t.name} is not documented in docs/learn/07_tests.md")


def check_cli(report: Report, cli: list[CliTest]) -> None:
    for t in cli:
        exit_code = t.value("EXIT")
        if exit_code is None:
            report.fail("cli", f"{t.name} (CMakeLists.txt:{t.line}) has no EXIT code")
        elif not re.fullmatch(r"\d+", exit_code) or int(exit_code) > 255:
            report.fail("cli", f"{t.name}: invalid EXIT '{exit_code}' (expected 0..255)")

        for key in ("STDOUT_REGEX", "STDERR_REGEX"):
            pattern = t.value(key)
            if pattern is None:
                continue
            try:
                re.compile(pattern)
            except re.error as exc:
                report.fail("cli", f"{t.name}: {key} '{pattern}' is not a valid regex ({exc})")

        args = t.fields.get("ARGS", [])
        stdout_file = t.value("STDOUT_FILE")
        inputs = [a for a in args if a.startswith(("tests/", "configs/"))]
        if stdout_file:
            inputs.append(stdout_file)
        for rel in inputs:
            if not (REPO_ROOT / rel).is_file():
                report.fail("cli", f"{t.name}: referenced fixture '{rel}' does not exist")

        if t.value("STDOUT_FILE") and t.value("STDOUT_REGEX"):
            report.warn("cli", f"{t.name}: both STDOUT_FILE and STDOUT_REGEX are set")

    names = {t.name for t in cli}
    cmake_text = CMAKE_FILE.read_text(encoding="utf-8")
    for name in ADD_TEST_RE.findall(cmake_text):
        if not name.startswith("cli_"):
            report.warn("cli", f"add_test(NAME {name}) bypasses ofdm_cli_test(); no exit-code check")
        elif name not in names:
            report.fail("cli", f"add_test(NAME {name}) is not defined via ofdm_cli_test()")
    report.counts["cli_tests"] = len(cli)


def check_run(report: Report, preset: str) -> None:
    ctest = shutil.which("ctest")
    if ctest is None:
        report.fail("run", "ctest was not found on PATH")
        return
    proc = subprocess.run(
        [ctest, "--preset", preset, "--output-on-failure"],
        cwd=REPO_ROOT,
        capture_output=True,
        text=True,
        timeout=3600,
    )
    output = proc.stdout + proc.stderr
    summary = re.search(r"(\d+)% tests passed, (\d+) tests failed out of (\d+)", output)
    if summary:
        report.counts["ctest_total"] = int(summary.group(3))
    if proc.returncode != 0:
        tail = "\n".join(output.splitlines()[-25:])
        report.fail("run", f"ctest --preset {preset} failed (exit {proc.returncode}):\n{tail}")
    elif summary and int(summary.group(2)) != 0:
        report.fail("run", f"ctest reported {summary.group(2)} failing tests")


# --------------------------------------------------------------------------- #
# main
# --------------------------------------------------------------------------- #
def locate_binary(preset: str) -> Path | None:
    candidates = [REPO_ROOT / "build" / preset / "unit_tests"]
    candidates += [p for p in sorted(REPO_ROOT.glob("build/*/unit_tests")) if p not in candidates]
    for candidate in candidates:
        if candidate.is_file():
            return candidate
    return None


def print_inventory(decls: list[TestDecl], cli: list[CliTest], discovered: dict[str, list[str]]) -> None:
    print("unit test sources")
    by_file: dict[str, list[TestDecl]] = {}
    for d in decls:
        by_file.setdefault(d.file, []).append(d)
    for src, items in by_file.items():
        suites = sorted({d.suite for d in items})
        param = sum(1 for d in items if d.parameterised)
        print(f"  {src:<32} {len(items):>2} decls ({param} parameterised)  suites: {', '.join(suites)}")
    print(f"  discovered: {sum(len(v) for v in discovered.values())} tests in {len(discovered)} suites")
    print("cli tests")
    for t in cli:
        print(f"  {t.name:<26} exit={t.value('EXIT')}  args={' '.join(t.fields.get('ARGS', []))}")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--preset", default="debug", help="CMake preset whose unit_tests binary is inspected (default: debug)")
    parser.add_argument("--binary", type=Path, help="explicit path to the unit_tests binary")
    parser.add_argument("--run", action="store_true", help="also run ctest --preset <preset>")
    parser.add_argument("--list", action="store_true", help="print the test inventory and exit")
    parser.add_argument("--json", type=Path, help="write the findings as JSON to this path")
    parser.add_argument("--quiet", action="store_true", help="only print failures and the summary")
    args = parser.parse_args(argv)

    report = Report()
    sources = load_unit_sources(report)
    decls, instantiations = load_test_decls(report, sources)
    cli = load_cli_tests(report)

    check_duplicates(report, decls, cli)
    check_parameterised(report, decls, instantiations)
    check_cli(report, cli)

    if DOC_FILE.is_file():
        check_docs(report, decls, instantiations, cli, DOC_FILE.read_text(encoding="utf-8"))
    else:
        report.warn("docs", f"{DOC_FILE.relative_to(REPO_ROOT)} is missing; documentation checks skipped")

    binary = args.binary or locate_binary(args.preset)
    discovered: dict[str, list[str]] = {}
    if binary is not None and binary.is_file():
        discovered = load_gtest_inventory(report, binary)
        check_discovery(report, decls, instantiations, discovered)
        if len(discovered) == 0:
            report.fail("discovery", f"{binary} reported no tests")
    else:
        report.warn("discovery", f"no unit_tests binary for preset '{args.preset}'; build it to enable discovery checks")

    if args.run:
        check_run(report, args.preset)

    report.counts["declarations"] = len(decls)
    report.counts["cli_tests"] = len(cli)

    if args.list:
        print_inventory(decls, cli, discovered)

    for finding in report.findings:
        if args.quiet and finding.level == "WARN":
            continue
        stream = sys.stderr if finding.level == "FAIL" else sys.stdout
        print(f"[{finding.level}] {finding.check}: {finding.message}", file=stream)

    if args.json:
        payload = {
            "ok": report.ok,
            "counts": report.counts,
            "errors": [f.message for f in report.errors],
            "warnings": [f.message for f in report.warnings],
        }
        args.json.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")

    print(
        f"checked {report.counts.get('declarations', 0)} unit test declarations and "
        f"{report.counts.get('cli_tests', 0)} CLI tests: "
        f"{len(report.errors)} error(s), {len(report.warnings)} warning(s)"
    )
    return 0 if report.ok else 1


if __name__ == "__main__":
    sys.exit(main())
