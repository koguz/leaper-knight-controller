#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
MAIN=${1:?usage: $0 MAIN_DIR [OUT_DIR]}
OUT=${2:-single_vs_multi_N20}
CFG=knight_warnsdorf_S2

before=$(ls -d rawmask_2*/ 2>/dev/null || true)
STATES=2 SEED=756619259 PIECES=knight MODES=warnsdorf \
    POP=500 GENS=1000 REPS=20 SIZES=20 \
    TEST_MIN=21 TEST_MAX=100 ./run_rawmask_experiments.sh
SINGLE=$(comm -13 <(echo "$before" | sort) <(ls -d rawmask_2*/ | sort) | tail -1)
SINGLE=${SINGLE%/}
echo "Single-size results in $SINGLE/"

mkdir -p "$OUT"
NMIN=5 NMAX=20 ./run_inrange_replay.sh "$OUT/inrange_multi.csv"  "$MAIN"/chrom_${CFG}_R*.txt
NMIN=5 NMAX=20 ./run_inrange_replay.sh "$OUT/inrange_single.csv" "$SINGLE"/chrom_${CFG}_R*.txt
python3 compare_single_vs_multi.py "$MAIN" "$SINGLE" "$OUT" "$CFG"
