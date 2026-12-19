#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
DIR=${1:?usage: $0 DIR [TEST_MIN] [TEST_MAX] [JOBS]}
DIR=${DIR%/}
TMIN=${2:-21}; TMAX=${3:-100}
JOBS=${4:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
OUT=replay_$(basename "$DIR").csv

make rawmask_replay canonical_replay >/dev/null

for c in "$DIR"/chrom_*.txt; do
    if grep -q '^classes ' "$c"; then tool=./canonical_replay; else tool=./rawmask_replay; fi
    for N in $(seq "$TMAX" -1 "$TMIN"); do echo "$tool $c $N"; done
done | xargs -P "$JOBS" -n 3 sh -c '
    run=$(basename "$1" .txt); run=${run#chrom_}
    "$0" "$1" "$2" | awk -v r="$run" "/^EXHAUSTIVE/ {
        for (i = 2; i <= NF; i++) { split(\$i, kv, \"=\"); v[kv[1]] = kv[2] }
        print r \",\" v[\"N\"] \",\" v[\"total\"] \",\" v[\"solved\"] \",\" v[\"best\"] \",\" v[\"avg\"] }"' \
  > "$OUT.tmp"
{ echo "run,N,total_starts,solved,best,avg_M"; sort -t, -k1,1 -k2,2n "$OUT.tmp"; } > "$OUT"
rm "$OUT.tmp"
echo "Wrote $OUT ($(($(wc -l < "$OUT") - 1)) rows)"

if [ -f "$DIR/results.csv" ]; then
    awk -F, '
        NR == FNR { if (FNR > 1) want[$1 "," $4] = $6 "," $8 "," $10; next }
        FNR > 1 { k = $1 "," $2; n++
                  if (!(k in want)) { missing++ }
                  else if (want[k] != $4 "," $5 "," $6) { diff++; if (diff <= 5) print "  differs: " k " got " $4 "," $5 "," $6 " expected " want[k] } }
        END { printf "Compared with results.csv: %d rows, %d differ, %d not in results.csv\n", n, diff, missing
              exit (diff > 0) }' "$DIR/results.csv" "$OUT"
fi
