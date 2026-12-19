import csv
import re
import statistics as st
import sys
from pathlib import Path

d = Path(sys.argv[1] if len(sys.argv) > 1 else "warnsdorff_agree")
KEYS = ["decisions", "agree", "baseline_sum", "unique_decisions", "unique_agree", "unique_baseline_sum"]
name_re = re.compile(r"(knight|leaper)_(plain|warnsdorf)_S(\d+)_R(\d+)")

runs = []
for f in sorted(d.glob("*_R*.txt")):
    m = name_re.fullmatch(f.stem)
    if not m:
        continue
    tot = dict.fromkeys(KEYS, 0.0)
    nlines = 0
    for line in f.read_text().splitlines():
        if not line.startswith("AGREE"):
            continue
        kv = dict(t.split("=") for t in line.split()[1:])
        for k in KEYS:
            tot[k] += float(kv[k])
        nlines += 1
    if nlines != 80:
        print(f"WARNING: {f.name} has {nlines} board sizes", file=sys.stderr)
    runs.append(dict(piece=m[1], mode=m[2], S=int(m[3]), rep=int(m[4]), boards=nlines, **tot,
                     agree_share=tot["agree"] / tot["decisions"],
                     baseline=tot["baseline_sum"] / tot["decisions"],
                     unique_frac=tot["unique_decisions"] / tot["decisions"],
                     unique_agree_share=tot["unique_agree"] / tot["unique_decisions"],
                     unique_baseline=tot["unique_baseline_sum"] / tot["unique_decisions"]))

with open(d / "per_run.csv", "w", newline="") as fh:
    w = csv.DictWriter(fh, fieldnames=list(runs[0].keys()))
    w.writeheader()
    w.writerows(runs)

rows = []
for piece in ("knight", "leaper"):
    for mode in ("plain", "warnsdorf"):
        for S in sorted({r["S"] for r in runs}):
            g = [r for r in runs if (r["piece"], r["mode"], r["S"]) == (piece, mode, S)]
            if not g:
                continue
            s = {k: sum(r[k] for r in g) for k in KEYS}
            a = [r["agree_share"] for r in g]
            rows.append(dict(
                piece=piece, mode=mode, S=S, n_runs=len(g), decisions=int(s["decisions"]),
                agree_pct=100 * s["agree"] / s["decisions"],
                baseline_pct=100 * s["baseline_sum"] / s["decisions"],
                run_agree_mean_pct=100 * st.mean(a), run_agree_sd_pct=100 * st.stdev(a),
                run_agree_min_pct=100 * min(a), run_agree_max_pct=100 * max(a),
                unique_frac_pct=100 * s["unique_decisions"] / s["decisions"],
                unique_agree_pct=100 * s["unique_agree"] / s["unique_decisions"],
                unique_baseline_pct=100 * s["unique_baseline_sum"] / s["unique_decisions"]))

with open(d / "summary_by_config.csv", "w", newline="") as fh:
    w = csv.DictWriter(fh, fieldnames=list(rows[0].keys()))
    w.writeheader()
    for r in rows:
        w.writerow({k: (f"{v:.2f}" if isinstance(v, float) else v) for k, v in r.items()})

print(f"{'config':<22}{'agree%':>8}{'random%':>9}{'run mean±sd':>16}{'uniq%':>7}{'u.agree%':>9}{'u.rand%':>8}")
for r in rows:
    print(f"{r['piece']}_{r['mode']}_S{r['S']:<6}".ljust(22)
          + f"{r['agree_pct']:8.2f}{r['baseline_pct']:9.2f}"
          + f"{r['run_agree_mean_pct']:9.2f}±{r['run_agree_sd_pct']:<6.2f}"
          + f"{r['unique_frac_pct']:7.1f}{r['unique_agree_pct']:9.2f}{r['unique_baseline_pct']:8.2f}")
