#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

before=$(ls -d canonical_*/ 2>/dev/null || true)
STATES="2 4 8" SEED=304060705 PIECES="leaper knight" MODES="plain warnsdorf" \
    POP=500 GENS=1000 REPS=20 SIZES=5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20 \
    TEST_MIN=21 TEST_MAX=100 ./run_canonical_experiments.sh
OUT=$(comm -13 <(echo "$before" | sort) <(ls -d canonical_*/ | sort) | tail -1)
OUT=${OUT%/}
echo "Symmetry-reduced results in $OUT/"

if [ $# -ge 1 ]; then
    python3 mannwhitney_compare.py "$1" "$OUT" --label-a rawmask --label-b canonical
fi
