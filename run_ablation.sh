#!/bin/sh
# ./run_ablation.sh [NMIN] [NMAX] [seed] [jobs]
set -e
NMIN=${1:-21}; NMAX=${2:-100}; SEED=${3:-1}; JOBS=${4:-$(sysctl -n hw.ncpu 2>/dev/null || nproc)}
for v in "" _base _low; do
    clang -O3 -Wall -Wextra -std=c11 -o warnsdorff_open$v warnsdorff_open$v.c
done
OUT=ablation_$(date +%Y%m%d_%H%M%S)
mkdir -p "$OUT"
# largest N first so the long jobs don't trail at the end
for n in $(seq "$NMAX" -1 "$NMIN"); do
    for p in leaper knight; do
        for v in "" _base _low; do echo "./warnsdorff_open$v --stats $n $p $SEED"; done
    done
done | xargs -P "$JOBS" -I{} sh -c '{}' > "$OUT/raw.csv"
{ echo "piece,variant,N,attempts,completed,completion_rate,mean_coverage,best_coverage"
  sort -t, -k1,1 -k2,2 -k3,3n "$OUT/raw.csv"; } > "$OUT/results.csv"
rm "$OUT/raw.csv"
echo "Wrote $OUT/results.csv"
