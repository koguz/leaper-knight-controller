#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
./run_ablation.sh 21 100 "${1:-1}" ${2:+"$2"}
