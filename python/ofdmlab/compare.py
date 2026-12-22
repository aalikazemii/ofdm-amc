"""Compare two result files line by line and print one table row for each block.

python3 -m ofdmlab.compare PYTHON.txt CPP.txt --block TAG:KEYS:NUMBERS:TITLE [--block ...]

A line starts with its TAG. KEYS further fields must be equal as text (for example a name and an index).
Then follow NUMBERS decimal numbers. A block agrees if max|a - b| / max|a| is below 1e-9.
With NUMBERS = 0 the whole line must be equal. Exit code: 0 = all blocks agree, 1 = difference.
"""
import argparse
import math

LIMIT = 1e-9


def lines_of(path, tag):
    with open(path, encoding="ascii") as f:
        return [line.split() for line in f if line.startswith(tag + " ")]


def numbers(fields):
    try:
        return [float(x) for x in fields]
    except ValueError:
        return None


def compare_block(a, b, keys, count):
    """Returns (largest relative error or None, list of different line pairs)."""
    different, pairs, scale = [], [], 0.0
    for i in range(max(len(a), len(b))):
        x = a[i] if i < len(a) else None
        y = b[i] if i < len(b) else None
        if x is None or y is None or len(x) != len(y) or x[:1 + keys] != y[:1 + keys]:
            different.append((x, y))
            continue
        if count == 0:
            if x != y:
                different.append((x, y))
            continue
        u, v = numbers(x[1 + keys:]), numbers(y[1 + keys:])
        if u is None or v is None or len(u) != count or not all(map(math.isfinite, u + v)):
            different.append((x, y))
            continue
        pairs.append((max(abs(p - q) for p, q in zip(u, v)), x, y))
        scale = max([scale] + [abs(p) for p in u])
    if count == 0:
        return None, different
    scale = scale or 1.0
    different += [(x, y) for d, x, y in pairs if d / scale >= LIMIT]
    return max([d / scale for d, _, _ in pairs], default=0.0), different


def main():
    parser = argparse.ArgumentParser(description="Compare the results of Python and C++")
    parser.add_argument("python_file")
    parser.add_argument("cpp_file")
    parser.add_argument("--block", action="append", required=True)
    args = parser.parse_args()

    print(f"\n{'Block':<28}{'Python':>8}{'C++':>8}{'Differ':>8}{'Max rel. error':>17}   Result")
    ok, total, examples, tags = True, 0, [], set()
    for block in args.block:
        tag, keys, count, title = block.split(":", 3)
        a, b = lines_of(args.python_file, tag), lines_of(args.cpp_file, tag)
        error, different = compare_block(a, b, int(keys), int(count))
        good = bool(a) and not different
        ok, total = ok and good, total + len(a)
        tags.add(tag)
        examples += different[:3]
        shown = "exact" if error is None else f"{error:.1e}"
        print(f"{title:<28}{len(a):>8}{len(b):>8}{len(different):>8}{shown:>17}   {'OK' if good else 'DIFFERENT'}")

    with open(args.cpp_file, encoding="ascii") as f:
        unknown = [line.rstrip() for line in f if not line.split() or line.split()[0] not in tags]
    if unknown:
        ok = False
        print(f"\nThe C++ output has {len(unknown)} unexpected line(s), for example: {unknown[0]!r}")
    if ok:
        print(f"\nALL BLOCKS AGREE ({total} lines compared)")
        return 0
    print("\nDIFFERENCES FOUND. First examples:")
    for x, y in examples[:6]:
        print("  Python:", " ".join(x) if x else "(line missing)")
        print("  C++:   ", " ".join(y) if y else "(line missing)")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
