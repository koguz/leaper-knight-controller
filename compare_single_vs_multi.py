import csv
import statistics as st
import sys
from collections import defaultdict
from pathlib import Path

from scipy.stats import fisher_exact, mannwhitneyu

multi_dir, single_dir, out_dir = map(Path, sys.argv[1:4])
config = sys.argv[4] if len(sys.argv) > 4 else "knight_warnsdorf_S2"
out_dir.mkdir(exist_ok=True)


def per_run(d):
    rows = defaultdict(dict)
    with open(d / "results.csv", newline="") as f:
        for r in csv.DictReader(f):
            if r["config"] == config:
                rows[r["run"]][int(r["N"])] = r
    out = {}
    for run, byN in sorted(rows.items()):
        if len(byN) != 80:
            sys.exit(f"{d}/{run}: {len(byN)} test sizes, expected 80")
        out[run] = dict(
            mean_cover_pct=st.mean(float(r["avg_pct"]) for r in byN.values()),
            cover_pct_N100=float(byN[100]["avg_pct"]),
            sizes_with_tour=sum(int(r["solved"]) > 0 for r in byN.values()),
            mean_solved_pct=st.mean(float(r["solved_pct"]) for r in byN.values()),
        )
    return out


def inrange(path):
    """mean over N of avg_M / N^2 (in %) per run, from run,N,avg_M rows"""
    if not path.exists():
        return None
    acc = defaultdict(list)
    with open(path, newline="") as f:
        for r in csv.DictReader(f):
            N = int(r["N"])
            acc[r["run"]].append(100 * float(r["avg_M"]) / (N * N))
    return {run: st.mean(v) for run, v in acc.items()}


groups = {"multi": per_run(multi_dir), "single": per_run(single_dir)}
for label in groups:
    ir = inrange(out_dir / f"inrange_{label}.csv")
    if ir:
        for run, v in ir.items():
            groups[label][run]["inrange_cover_pct"] = v

with open(out_dir / "per_run.csv", "w", newline="") as f:
    w = None
    for label, runs in groups.items():
        for run, vals in runs.items():
            row = {"group": label, "run": run, **vals}
            if w is None:
                w = csv.DictWriter(f, fieldnames=list(row.keys()))
                w.writeheader()
            w.writerow(row)


def desc(x):
    return f"{st.mean(x):.2f} ± {st.stdev(x):.2f} (median {st.median(x):.2f}, {min(x):.2f}–{max(x):.2f})"


tests = []
print(f"config {config}: multi = {multi_dir}, single = {single_dir}")
for metric, name in [("mean_cover_pct", "main: mean coverage N=21..100 (%)"),
                     ("cover_pct_N100", "secondary: coverage at N=100 (%)"),
                     ("inrange_cover_pct", "in-range: mean coverage N=5..20 (%)")]:
    if not all(metric in v for g in groups.values() for v in g.values()):
        continue
    a = [v[metric] for v in groups["single"].values()]
    b = [v[metric] for v in groups["multi"].values()]
    res = mannwhitneyu(a, b, alternative="two-sided", method="auto")
    A = res.statistic / (len(a) * len(b))
    tests.append(dict(metric=metric, test="mann-whitney (two-sided)",
                      single_mean=st.mean(a), single_sd=st.stdev(a), single_median=st.median(a),
                      multi_mean=st.mean(b), multi_sd=st.stdev(b), multi_median=st.median(b),
                      n_single=len(a), n_multi=len(b), U=res.statistic, p=res.pvalue,
                      A12_single_gt_multi=A, rank_biserial=2 * A - 1))
    print(f"\n{name}\n  single: {desc(a)}\n  multi:  {desc(b)}\n"
          f"  U={res.statistic:.1f}  p={res.pvalue:.3g}  A12={A:.3f}  r={2 * A - 1:+.3f}")

ts = sum(v["sizes_with_tour"] == 80 for v in groups["single"].values())
tm = sum(v["sizes_with_tour"] == 80 for v in groups["multi"].values())
ns, nm = len(groups["single"]), len(groups["multi"])
odds, p = fisher_exact([[ts, ns - ts], [tm, nm - tm]], alternative="two-sided")
tests.append(dict(metric="runs_touring_all_80_sizes", test="fisher exact (two-sided)",
                  single_mean=ts, multi_mean=tm, n_single=ns, n_multi=nm, p=p))
print(f"\nruns with a complete tour on all 80 test sizes\n"
      f"  single: {ts}/{ns}   multi: {tm}/{nm}   Fisher p={p:.3g}")
sw = [v["sizes_with_tour"] for v in groups["single"].values()]
print(f"  single runs, test sizes with a tour: {sorted(sw)}")

with open(out_dir / "single_vs_multi.csv", "w", newline="") as f:
    keys = list(dict.fromkeys(k for t in tests for k in t))
    w = csv.DictWriter(f, fieldnames=keys)
    w.writeheader()
    for t in tests:
        w.writerow({k: (f"{v:.6g}" if isinstance(v, float) else v) for k, v in t.items()})
