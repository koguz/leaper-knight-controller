#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"

[ $# -ge 3 ] || { echo "Usage: $0 OUTDIR SRCDIR SRCDIR [...]" >&2; exit 1; }
OUT=$1; shift
[ -e "$OUT" ] && { echo "$OUT already exists, refusing to overwrite" >&2; exit 1; }

for d in "$@"; do
    grep -q "All done" "$d/experiment.log" || { echo "$d is not finished" >&2; exit 1; }
done
mkdir -p "$OUT"

# sort key: piece (leaper before knight, as in the matrix), mode, states, then
# the remaining key columns. $cfg_col is the column holding the config name.
merge_csv() {
    local name=$1 cfg_col=$2 extra_sort=$3
    shift 3
    head -1 "$1/$name" > "$OUT/$name"
    for d in "$@"; do tail -n +2 "$d/$name"; done |
        awk -F, -v c="$cfg_col" '{
            split($c, p, "_"); s = p[3]; sub(/^S/, "", s)
            printf "%d\t%s\t%03d\t%s\n", (p[1] == "leaper" ? 0 : 1), p[2], s, $0
        }' | sort -t$'\t' -k1,1n -k2,2 -k3,3n $extra_sort | cut -f4- >> "$OUT/$name"
}

# -s keeps each source's original row order (rep, N) within a config.
merge_csv training.csv        2 "-s" "$@"
merge_csv results.csv         2 "-s" "$@"
merge_csv runs_summary.csv    2 "-s" "$@"
merge_csv summary_by_config.csv 1 "-s" "$@"
merge_csv summary_by_N.csv    1 "-s" "$@"

for d in "$@"; do
    cp "$d"/chrom_*.txt "$OUT"/
    cp "$d/experiment.log" "$OUT/experiment_$(basename "$d").log"
done

{
    echo "Merged from: $*"
    echo ""
    echo "==== SUMMARY (exhaustive starts; mean ± sd over runs) ===="
    printf "%-22s %5s %6s %18s %18s %18s %16s\n" \
        "config" "runs" "early" "mean_solved%" "mean_cover%" "solved%@Nmax" "train_s"
    awk -F, 'NR > 1 {
        printf "%-22s %5d %6d %8.2f ± %-7.2f %8.2f ± %-7.2f %8.2f ± %-7.2f %7.1f ± %-6.1f\n",
            $1, $2, $3, $4, $5, $8, $9, $16, $17, $24, $25
    }' "$OUT/summary_by_config.csv"
} | tee "$OUT/merged_summary.txt"
