"""Decision point DP3: compares the results of scripts/phase3/run_dp3.sh with theory.

Usage: python3 -m ofdmlab.phase3.dp3_check RESULT_FOLDER CONFIG_FOLDER

Limits (fixed before the simulations):
  AC-5  QPSK BER with perfect CSI within +-10 % of theory [R-2], 0 to 30 dB, EPA and EVA
  AC-6  LS error on EPA falls by 10 +-1 dB for each 10 dB of SNR, 0 to 30 dB
        loss of LS against perfect CSI at a BER of 1e-3: at most 3.5 dB (EPA, QPSK)
  AC-7  ZF and unbiased MMSE: the same number of bit errors; loss of plain MMSE is reported
Additional checks: LS results within +-10 % of theory up to 30 dB, estimation error within +-5 % of theory.
Only the Python standard library is needed.
"""
import csv
import json
import math
import os
import sys

from ..estimation import fading_ber, fading_ber_ls, ls_error
from ..ofdm_tx import Layout
from .chain import profile_of

TARGET = 1e-3


class Report:
    def __init__(self, title="DP3 SIMULATIONS"):
        self.title, self.items = title, []

    def add(self, name, ok, text):
        self.items.append((name, ok, text))

    def finish(self):
        print("\nSummary")
        for name, ok, text in self.items:
            print(f"  {'PASS' if ok else 'FAIL'}  {name:<64}{text}")
        ok = all(i[1] for i in self.items)
        print(f"\n{self.title}: {'ALL LIMITS MET' if ok else 'LIMIT MISSED'}")
        return 0 if ok else 1


def layout_of(spacing):
    return Layout(256, 200, 18, 14, spacing)


def load(folder, configs, name):
    """Rows of a result file. The file must belong to the configuration in the repository."""
    with open(os.path.join(configs, name + ".json"), encoding="utf-8") as f:
        config = json.load(f)
    with open(os.path.join(folder, name + "_run.json"), encoding="utf-8") as f:
        used = json.load(f)["config"]
    for part, values in config.items():
        same = used.get(part) == values if not isinstance(values, dict) else \
            all(used.get(part, {}).get(k) == v for k, v in values.items())
        if not same:
            raise SystemExit(f"{name}: the result file was made with another configuration ({part}). Run run_dp3.sh again.")
    with open(os.path.join(folder, name + ".csv"), encoding="ascii", newline="") as f:
        rows = [{k: float(v) for k, v in row.items()} for row in csv.DictReader(f)]
    start, stop, step = config["sweep"]["snr_db"]
    if len(rows) != round((stop - start) / step) + 1 or any(r["frames"] != config["sweep"]["max_frames"] for r in rows):
        raise SystemExit(f"{name}: the result file is not complete")
    return rows


def ber_table(title, rows, theory, limit_to=30.0):
    print(f"\n{title}\n{'SNR (dB)':>10}{'Frames':>10}{'BER theory':>13}{'BER C++':>13}{'Difference':>12}")
    worst = 0.0
    for r in rows:
        want = theory(r["snr_db"])
        error = r["ber"] / want - 1
        checked = r["snr_db"] <= limit_to
        if checked:
            worst = max(worst, abs(error))
        print(f"{r['snr_db']:>10.0f}{r['frames']:>10.0f}{want:>13.4e}{r['ber']:>13.4e}{100 * error:>+11.2f}%"
              f"{'' if checked else '   (reported only)'}")
    return worst


def snr_at_target(rows):
    """SNR for BER 1e-3 from a straight line through log10(BER), least squares."""
    x, y = [r["snr_db"] for r in rows], [math.log10(r["ber"]) for r in rows]
    mx, my = sum(x) / len(x), sum(y) / len(y)
    slope = sum((a - mx) * (b - my) for a, b in zip(x, y)) / sum((a - mx) ** 2 for a in x)
    return mx + (math.log10(TARGET) - my) / slope


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    folder, configs = sys.argv[1:]
    get = lambda name: load(folder, configs, name)
    report = Report()
    epa, eva = profile_of("EPA"), profile_of("EVA")
    theory = {"epa_ls": lambda s: fading_ber_ls(layout_of(8), epa, s),
              "eva_ls": lambda s: fading_ber_ls(layout_of(8), eva, s),
              "eva_ls_spacing4": lambda s: fading_ber_ls(layout_of(4), eva, s)}

    print("DP3: channel estimation and equalisation in Rayleigh fading")
    high = {n: get(f"dp3_epa_{n}_high") for n in ("perfect", "ls")}
    fives = lambda rows: [r for r in rows if r["snr_db"] % 5 == 0]
    for name, rows in (("EPA", get("dp3_epa_perfect_low") + fives(high["perfect"])), ("EVA", get("dp3_eva_perfect"))):
        worst = ber_table(f"QPSK, perfect CSI, ZF, {name}", rows, fading_ber)
        report.add(f"AC-5: BER with perfect CSI, {name}, 0 to 30 dB, +-10 %", worst <= 0.10, f"largest {100 * worst:.1f} %")
    for key, title, rows in (("epa_ls", "EPA, pilot spacing 8", get("dp3_epa_ls_low") + fives(high["ls"])),
                             ("eva_ls", "EVA, pilot spacing 8", get("dp3_eva_ls")),
                             ("eva_ls_spacing4", "EVA, pilot spacing 4", get("dp3_eva_ls_spacing4"))):
        worst = ber_table(f"QPSK, LS estimation, ZF, {title}", rows, theory[key])
        report.add(f"BER with LS, {title}, up to 30 dB, +-10 %", worst <= 0.10, f"largest {100 * worst:.1f} %")

    perfect, ls = snr_at_target(high["perfect"]), snr_at_target(high["ls"])
    line = lambda f: snr_at_target([{"snr_db": float(s), "ber": f(s)} for s in range(25, 32)])
    expected = line(theory["epa_ls"]) - line(fading_ber)
    loss = ls - perfect
    print(f"\nLoss of LS at BER 1e-3 (EPA, QPSK)\n  perfect CSI {perfect:.2f} dB, LS {ls:.2f} dB: loss {loss:.2f} dB"
          f" (theory {expected:.2f} dB, limit 3.5 dB)")
    report.add("AC-6: loss of LS at BER 1e-3, at most 3.5 dB", loss <= 3.5, f"{loss:.2f} dB")
    report.add("Loss of LS within 0.3 dB of theory", abs(loss - expected) <= 0.3, f"{loss - expected:+.2f} dB")

    with open(os.path.join(folder, "estimation_mse.csv"), encoding="ascii", newline="") as f:
        mse = {(r["profile"], int(r["pilot_spacing"]), int(r["snr_db"])): float(r["mse"]) for r in csv.DictReader(f)}
    cases = (("EPA", 8), ("EVA", 8), ("EVA", 4))
    if set(mse) != {(p, d, s) for p, d in cases for s in range(0, 41, 10)}:
        raise SystemExit("estimation_mse.csv: wrong set of rows")
    print(f"\nMean squared error of the LS estimate\n{'Profile':>8}{'Spacing':>9}{'SNR (dB)':>10}{'Theory':>13}{'C++':>13}"
          f"{'Difference':>12}{'Change':>11}")
    worst, slopes = 0.0, []
    for p, d in cases:
        for s in range(0, 41, 10):
            want = ls_error(layout_of(d), profile_of(p), 10.0 ** (-s / 10))
            error = mse[p, d, s] / want - 1
            worst = max(worst, abs(error))
            change = 10 * math.log10(mse[p, d, s] / mse[p, d, s - 10]) if s else None
            if p == "EPA" and 0 < s <= 30:
                slopes.append(change)
            print(f"{p:>8}{d:>9}{s:>10}{want:>13.4e}{mse[p, d, s]:>13.4e}{100 * error:>+11.2f}%"
                  f"{'' if change is None else f'{change:+.2f} dB':>11}")
    report.add("AC-6: LS error on EPA, -10 +-1 dB for each 10 dB, 0 to 30 dB", all(abs(c + 10) <= 1 for c in slopes),
               " ".join(f"{c:+.2f}" for c in slopes) + " dB")
    report.add("LS error within +-5 % of theory, all cases", worst <= 0.05, f"largest {100 * worst:.1f} %")

    print(f"\nEqualisers, EPA, perfect CSI\n{'Modulation':>12}{'SNR (dB)':>10}{'BER ZF':>13}{'BER unbiased':>14}"
          f"{'BER MMSE':>13}{'MMSE / ZF':>11}{'about':>10}")
    identical, ratios = True, []
    for m in (16, 64):
        zf, plain, unbiased = (get(f"dp3_epa_{m}qam_{e}") for e in ("zf", "mmse", "mmse_unbiased"))
        for a, b, c in zip(zf, plain, unbiased):
            identical = identical and a["bit_errors"] == c["bit_errors"] and a["packet_errors"] == c["packet_errors"]
            ratio = b["ber"] / a["ber"]
            ratios.append(10 * math.log10(ratio))
            print(f"{f'{m}-QAM':>12}{a['snr_db']:>10.0f}{a['ber']:>13.4e}{c['ber']:>14.4e}{b['ber']:>13.4e}{ratio:>11.3f}"
                  f"{ratios[-1]:>7.2f} dB")
    print("  'about': loss in dB, because the BER in fading falls by a factor of 10 for each 10 dB")
    report.add("AC-7: ZF and unbiased MMSE give the same bit and packet errors", identical, "exact" if identical else "different")
    report.add("AC-7: loss of plain MMSE documented", all(math.isfinite(r) for r in ratios), f"{min(ratios):.2f} to {max(ratios):.2f} dB")
    return report.finish()


if __name__ == "__main__":
    raise SystemExit(main())
