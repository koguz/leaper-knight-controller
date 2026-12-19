#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=${1:-main_matrix_merged}

dirs=()
run_batch() { # states base_seed
    local before after
    sleep 1   # result dirs are named by the second; keep batches apart
    before=$(ls -d rawmask_2*/ 2>/dev/null || true)
    STATES="$1" SEED="$2" PIECES="leaper knight" MODES="plain warnsdorf" \
        POP=500 GENS=1000 REPS=20 SIZES=5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20 \
        TEST_MIN=21 TEST_MAX=100 ./run_rawmask_experiments.sh
    after=$(comm -13 <(echo "$before" | sort) <(ls -d rawmask_2*/ | sort) | tail -1)
    [ -n "$after" ] || { echo "could not find the result dir of batch S=$1" >&2; exit 1; }
    dirs+=("${after%/}")
}

run_batch "1"   198288159
run_batch "2"   899038054
run_batch "4 8" 674345591
run_batch "16"  706343463

./merge_rawmask_results.sh "$OUT" "${dirs[@]}"
echo "Merged results in $OUT/ (from ${dirs[*]})"
