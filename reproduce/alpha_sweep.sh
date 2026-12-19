#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

before=$(ls -d rawmask_alpha_*/ 2>/dev/null || true)
PIECE_STATES="knight:2 leaper:8" ALPHAS="0.25 0.5 2" SEED=564153015 \
    POP=500 GENS=1000 REPS=20 SIZES=5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20 \
    TEST_MIN=21 TEST_MAX=100 ./run_rawmask_alpha_experiments.sh
OUT=$(comm -13 <(echo "$before" | sort) <(ls -d rawmask_alpha_*/ | sort) | tail -1)
OUT=${OUT%/}
echo "Alpha sweep results in $OUT/"
