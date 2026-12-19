import argparse
import csv
import itertools
import sys
from collections import defaultdict
from pathlib import Path

import numpy as np
from scipy.stats import mannwhitneyu

METRICS = ["mean_cover_pct", "mean_solved_pct", "solved_pct_at_Nmax"]


def load(d):
    runs = defaultdict(lambda: defaultdict(list))
    with open(Path(d) / "runs_summary.csv", newline="") as f:
        for row in csv.DictReader(f):
            for m in METRICS:
                if row[m] != "":
                    runs[row["config"]][m].append(float(row[m]))
    return runs


def holm(ps):
    order = np.argsort(ps)
    adj = np.empty(len(ps))
    running = 0.0
    for rank, i in enumerate(order):
        running = max(running, (len(ps) - rank) * ps[i])
        adj[i] = min(1.0, running)
    return adj


def test(x, y):
    x, y = np.asarray(x), np.asarray(y)
    both = np.concatenate([x, y])
    if np.all(both == both[0]):  # e.g. all zeros: no evidence of a difference
        return len(x) * len(y) / 2, 1.0, 0.5, "identical"
    ties =len(np.unique(np.concatenate([x, y]))) < len(x) + len(y)
    method = "asymptotic" if ties else "exact"
    res = mannwhitneyu(x, y, alternative="two-sided", method=method)
    a = res.statistic / (len(x) * len(y))
    return res.statistic, res.pvalue, a, method


def piece_of(cfg):
    return cfg.split("_")[0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir_a")
    ap.add_argument("dir_b", nargs="?")
    ap.add_argument("--label-a", default="A")
    ap.add_argument("--label-b", default="B")
    args = ap.parse_args()

    A = load(args.dir_a)
    B = load(args.dir_b) if args.dir_b else None
    rows = []

    # family 1: within DIR_A, all config pairs of the same piece
    by_piece = defaultdict(list)
    for c in A:
        by_piece[piece_of(c)].append(c)
    for piece, cfgs in by_piece.items():
        for m in METRICS:
            group = []
            for c1, c2 in itertools.combinations(cfgs, 2):
                x, y = A[c1][m], A[c2][m]
                if not x or not y:
                    continue
                u, p, a, meth = test(x, y)
                group.append(dict(family="within", piece=piece, metric=m,
                                  a=f"{args.label_a}:{c1}", b=f"{args.label_a}:{c2}",
                                  n_a=len(x), n_b=len(y),
                                  median_a=np.median(x), median_b=np.median(y),
                                  U=u, p=p, A12=a, r=2 * a - 1, method=meth))
            for g, padj in zip(group, holm([g["p"] for g in group]) if group else []):
                g["p_holm"] = padj
            rows += group

    # family 2: DIR_A vs DIR_B, same config
    if B is not None:
        common = [c for c in A if c in B]
        for piece in sorted({piece_of(c) for c in common}):
            for m in METRICS:
                group = []
                for c in [c for c in common if piece_of(c) == piece]:
                    x, y = A[c][m], B[c][m]
                    if not x or not y:
                        continue
                    u, p, a, meth = test(x, y)
                    group.append(dict(family="across", piece=piece, metric=m,
                                      a=f"{args.label_a}:{c}", b=f"{args.label_b}:{c}",
                                      n_a=len(x), n_b=len(y),
                                      median_a=np.median(x), median_b=np.median(y),
                                      U=u, p=p, A12=a, r=2 * a - 1, method=meth))
                for g, padj in zip(group, holm([g["p"] for g in group]) if group else []):
                    g["p_holm"] = padj
                rows += group

    out = Path(args.dir_a) / "mannwhitney.csv"
    cols = ["family", "piece", "metric", "a", "b", "n_a", "n_b", "median_a",
            "median_b", "U", "p", "p_holm", "A12", "r", "method"]
    with open(out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=cols)
        w.writeheader()
        for r in rows:
            w.writerow({k: (f"{v:.6g}" if isinstance(v, float) else v) for k, v in r.items()})

    for r in rows:
        if r["metric"] != "mean_cover_pct" and r["p_holm"] >= 0.05:
            continue
        star = "***" if r["p_holm"] < 0.001 else "**" if r["p_holm"] < 0.01 else "*" if r["p_holm"] < 0.05 else "ns"
        print(f"{r['family']:6} {r['metric']:18} {r['a']:32} vs {r['b']:32} "
              f"med {r['median_a']:7.2f} vs {r['median_b']:7.2f}  U={r['U']:6.1f} "
              f"p={r['p']:.2e} p_holm={r['p_holm']:.2e} r={r['r']:+.2f} {star}")
    print(f"\nwrote {out} ({len(rows)} tests)", file=sys.stderr)


if __name__ == "__main__":
    main()
