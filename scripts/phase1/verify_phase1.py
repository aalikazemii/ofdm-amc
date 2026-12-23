#!/usr/bin/env python3
"""Independent Phase 1 acceptance check (does not reuse any C++ code or test).

1. Frozen headers: every header in brief section 5 must match include/ofdm/... token for token
   (comments and whitespace ignored, so clang-format and extra comments are allowed).
2. ofdm_sim --describe: every number is recomputed here from the JSON config and the 3GPP tables
   and compared with what the binary prints.

Usage:
  python3 scripts/phase1/verify_phase1.py --brief docs/plan/phase1/PHASE1_IMPLEMENTATION_BRIEF.md \
                           --repo ~/fara/ofdm-amc --sim ~/fara/ofdm-amc/build/release/ofdm_sim
Exit code 0 = all checks passed.
"""
import argparse, json, math, re, subprocess, sys
from pathlib import Path

FAIL = []
def check(ok, what):
    print(("  PASS  " if ok else "  FAIL  ") + what)
    if not ok:
        FAIL.append(what)

# ----------------------------------------------------------------------------- headers
def tokens(code):
    code = re.sub(r"/\*.*?\*/", " ", code, flags=re.S)
    code = re.sub(r"//[^\n]*", " ", code)
    return re.findall(r"[A-Za-z_]\w*|\d[\w.]*|::|->|<=|>=|==|!=|&&|\|\||\S", code)

def brief_headers(md):
    sec = md[md.index("## 5. Frozen interfaces"):md.index("## 6. Implementation details")]
    out = {}
    for part in re.split(r"\n### 5\.\d+ ", sec)[1:]:
        head = part.splitlines()[0]
        for blk in re.findall(r"```cpp\n(.*?)```", part, re.S):
            m = re.match(r"// (link/\w+\.hpp)", blk.splitlines()[0])
            path = "include/ofdm/" + m.group(1) if m else re.search(r"`(include/ofdm/[^`]+\.hpp)`", head).group(1)
            out[path] = blk
    return out

def check_headers(brief, repo):
    print("\n[1] Frozen headers vs brief section 5")
    hdrs = brief_headers(Path(brief).read_text(encoding="utf-8"))
    check(len(hdrs) == 20, f"brief defines 20 headers (found {len(hdrs)})")
    for path, ref in sorted(hdrs.items()):
        f = Path(repo) / path
        if not f.exists():
            check(False, f"{path} exists"); continue
        a, b = tokens(ref), tokens(f.read_text(encoding="utf-8"))
        if path.endswith("core/rng.hpp"):
            # The brief allows the Rng member definitions to be added inline in this header, inside
            # the same namespace: compare everything up to the namespace's closing brace.
            if a and a[-1] == "}":
                a = a[:-1]
            ok = b[:len(a)] == a
            if not ok:
                i = next((k for k in range(min(len(a), len(b))) if a[k] != b[k]), min(len(a), len(b)))
                ctx = lambda t: " ".join(t[max(0, i - 8):i + 8])
                print(f"        first difference at token {i}:\n          brief: {ctx(a)}\n          repo : {ctx(b)}")
            check(ok, f"{path} (declarations identical; inline definitions allowed after)")
        else:
            ok = a == b
            if not ok:
                i = next((k for k in range(min(len(a), len(b))) if a[k] != b[k]), min(len(a), len(b)))
                ctx = lambda t: " ".join(t[max(0, i - 8):i + 8])
                print(f"        first difference at token {i}:\n          brief: {ctx(a)}\n          repo : {ctx(b)}")
            check(ok, path)
    extra = sorted(str(p.relative_to(repo)) for p in (Path(repo) / "include/ofdm").rglob("*.hpp")
                   if str(p.relative_to(repo)) not in hdrs)
    check(not extra, f"no headers beyond the 20 frozen ones {extra if extra else ''}")

# ----------------------------------------------------------------------------- physics
TABLES = {  # 3GPP TS 36.104 Annex B: delays (ns), powers (dB)
    "EPA": ([0, 30, 70, 90, 110, 190, 410], [0, -1, -2, -3, -8, -17.2, -20.8]),
    "EVA": ([0, 30, 150, 310, 370, 710, 1090, 1730, 2510], [0, -1.5, -1.4, -3.6, -0.6, -9.1, -7, -12, -16.9]),
    "ETU": ([0, 50, 120, 200, 230, 500, 1600, 2300, 5000], [-1, -1, -1, 0, 0, 0, -3, -5, -7]),
}

def rnd(x):  # C9: half away from zero
    return int(math.floor(abs(x) + 0.5)) * (1 if x >= 0 else -1)

def j0(x):
    try:
        from scipy.special import j0 as sj0
        return float(sj0(x))
    except Exception:  # SciPy missing or broken (e.g. NumPy/SciPy ABI mismatch): Simpson on (1/pi) int_0^pi cos(x sin t) dt, different method from the C++ one
        n = 20000
        h = math.pi / n
        s = sum((1 if k in (0, n) else 4 if k % 2 else 2) * math.cos(x * math.sin(k * h)) for k in range(n + 1))
        return s * h / 3 / math.pi

DEFAULTS = {
    "profile": "default",
    "ofdm": {"n_fft": 256, "n_active_subcarriers": 200, "n_cp": 18, "n_symbols_per_frame": 14,
             "pilot_spacing": 8, "subcarrier_spacing_hz": 15000.0},
    "packet": {"payload_bits_per_packet": 1024},
    "channel": {"type": "tdl", "pdp": "EPA", "exp_taps": 5, "exp_decay_samples": 1.0,
                "doppler_hz": 70.0, "rho": -1.0},
}

def expected(cfg_file):
    raw = json.loads(Path(cfg_file).read_text(encoding="utf-8"))
    c = {k: (dict(v, **raw.get(k, {})) if isinstance(v, dict) else raw.get(k, v)) for k, v in DEFAULTS.items()}
    o, ch = c["ofdm"], c["channel"]
    N, K, Ncp, Ns, Df, df = (o["n_fft"], o["n_active_subcarriers"], o["n_cp"], o["n_symbols_per_frame"],
                             o["pilot_spacing"], o["subcarrier_spacing_hz"])
    fs = N * df
    tframe = Ns * (N + Ncp) / fs
    npil = math.ceil(K / Df); ndat = K - npil; nnull = N - K; dre = Ns * ndat
    eta = (ndat / K) * N / (N + Ncp)
    if ch["type"] == "awgn":
        dmax = 0
    elif ch["pdp"] == "EXP":
        dmax = ch["exp_taps"] - 1
    else:
        dmax = max(rnd(t * 1e-9 * fs) for t in TABLES[ch["pdp"]][0])
    rho = ch["rho"] if ch["rho"] >= 0 else j0(2 * math.pi * ch["doppler_hz"] * tframe)
    Lp = c["packet"]["payload_bits_per_packet"] + 16
    rows = []
    for name, k in (("QPSK", 2), ("16-QAM", 4), ("64-QAM", 6)):
        bits = dre * k; pk = bits // Lp; pad = bits - pk * Lp
        gp = pk * c["packet"]["payload_bits_per_packet"] / tframe
        rows.append((name, str(bits), str(pk), str(pad), f"{gp / 1e6:.3f}", f"{gp / (K * df):.3f}"))
    return {
        "profile": c["profile"], "params": f"{N} / {K} / {Ncp} / {Df}",
        "fs": f"{fs / 1e6:.3f}", "ts": f"{1e9 / fs:.2f}",
        "times": f"{N / fs * 1e6:.2f} / {Ncp / fs * 1e6:.2f} / {(N + Ncp) / fs * 1e6:.2f}",
        "tframe": f"{tframe * 1e3:.4f}", "nsym": str(Ns),
        "counts": f"{npil} / {ndat} / {nnull}", "dre": str(dre), "eta": f"{eta:.4f}",
        "channel": f"{ch['type']} {ch['pdp']}" if ch["type"] != "awgn" else "awgn",
        "dmax": str(dmax), "rho": f"{rho:.4f}", "rows": rows,
    }

def check_describe(sim, repo, cfg):
    print(f"\n[2] ofdm_sim --describe vs independent computation: {cfg}")
    r = subprocess.run([sim, "--config", cfg, "--describe"], cwd=repo, capture_output=True, text=True)
    check(r.returncode == 0, f"exit code 0 (got {r.returncode})")
    out = r.stdout
    e = expected(Path(repo) / cfg)
    def grab(rx):
        m = re.search(rx, out, re.M)
        return m.groups() if m else None
    g = grab(r"^profile\s+(\S+)");                                   check(g == (e["profile"],), f"profile {g} == {e['profile']}")
    g = grab(r"^N / K / N_CP / D_f\s+(\d+ / \d+ / \d+ / \d+)");      check(g == (e["params"],), f"N/K/N_CP/D_f {g} == {e['params']}")
    g = grab(r"^F_s\s+([\d.]+) MHz\s+T_s ([\d.]+) ns");             check(g == (e["fs"], e["ts"]), f"F_s, T_s {g} == {(e['fs'], e['ts'])}")
    g = grab(r"^T_u / T_CP / T_sym\s+([\d.]+ / [\d.]+ / [\d.]+) us"); check(g == (e["times"],), f"T_u/T_CP/T_sym {g} == {e['times']}")
    g = grab(r"^T_frame\s+([\d.]+) ms \((\d+) symbols\)");          check(g == (e["tframe"], e["nsym"]), f"T_frame {g} == {(e['tframe'], e['nsym'])}")
    g = grab(r"per symbol\s+(\d+ / \d+ / \d+)\s+data RE per frame (\d+)"); check(g == (e["counts"], e["dre"]), f"pilots/data/null, RE {g} == {(e['counts'], e['dre'])}")
    g = grab(r"^efficiency eta\s+([\d.]+)");                         check(g == (e["eta"],), f"eta {g} == {e['eta']}")
    g = grab(r"^channel\s+(.+?), L-1 = (\d+) samples, rho = ([\d.]+)"); check(g == (e["channel"], e["dmax"], e["rho"]), f"channel {g} == {(e['channel'], e['dmax'], e['rho'])}")
    for row in e["rows"]:
        g = grab(r"^" + re.escape(row[0]) + r"\s+(\d+)\s+(\d+)\s+(\d+)\s+([\d.]+)\s+([\d.]+)\s*$")
        check(g == row[1:], f"{row[0]} bits/pkts/pad/Mbps/SE {g} == {row[1:]}")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--brief", required=True)
    ap.add_argument("--repo", required=True)
    ap.add_argument("--sim", required=True)
    a = ap.parse_args()
    check_headers(a.brief, a.repo)
    for cfg in ("configs/default.json", "configs/demo.json"):
        check_describe(a.sim, a.repo, cfg)
    print(f"\n{'ALL CHECKS PASSED' if not FAIL else f'{len(FAIL)} CHECK(S) FAILED'}")
    sys.exit(1 if FAIL else 0)

if __name__ == "__main__":
    main()
