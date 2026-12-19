#!/bin/bash
# ./run_inrange_replay.sh OUT_CSV CHROM_FILE [CHROM_FILE ...]
#   NMIN=5 NMAX=20 (environment)
set -euo pipefail
cd "$(dirname "$0")"
NMIN=${NMIN:-5}
NMAX=${NMAX:-20}
out=$1; shift
echo "run,N,avg_M" > "$out"
for c in "$@"; do
    run=$(basename "$c" .txt); run=${run#chrom_}
    for N in $(seq "$NMIN" "$NMAX"); do
        ./rawmask_replay "$c" "$N" | awk -v r="$run" '/^EXHAUSTIVE/ {
            for (i = 2; i <= NF; i++) { split($i, a, "="); v[a[1]] = a[2] }
            print r "," v["N"] "," v["avg"] }'
    done
done >> "$out"
