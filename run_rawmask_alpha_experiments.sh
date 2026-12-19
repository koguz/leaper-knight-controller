set -euo pipefail
cd "$(dirname "$0")"

POP=${POP:-500}
GENS=${GENS:-1000}
REPS=${REPS:-20}
SIZES=${SIZES:-5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20}
PIECE_STATES=${PIECE_STATES:-knight:4 leaper:8}
ALPHAS=${ALPHAS:-0.25 0.5 2}
TEST_MIN=${TEST_MIN:-21}
TEST_MAX=${TEST_MAX:-100}
JOBS=${JOBS:-$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)}
SEED=${SEED:-$(( (RANDOM << 15 | RANDOM) + 1 ))}

SIZS=$(echo "$SIZES" | tr ',' '-')
STAMP=$(date +%Y%m%d_%H%M%S)
OUTDIR=rawmask_alpha_${STAMP}
LOG=$OUTDIR/experiment.log
CSV=$OUTDIR/results.csv
TRAIN_CSV=$OUTDIR/training.csv
RUNS_CSV=$OUTDIR/runs_summary.csv
CONF_CSV=$OUTDIR/summary_by_config.csv
BYN_CSV=$OUTDIR/summary_by_N.csv
mkdir -p "$OUTDIR"

log() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$LOG"; }

# wall-clock seconds with sub-second precision where available
# (bash >= 5 has EPOCHREALTIME; some locales print it with a comma)
now() {
    if [ -n "${EPOCHREALTIME:-}" ]; then echo "${EPOCHREALTIME/,/.}"
    else date +%s; fi
}
elapsed() { awk -v a="$1" -v b="$2" 'BEGIN { printf "%.3f", b - a }'; }

log "Raw-mask GA alpha sweep (warnsdorf mode)"
log "piece:states={$PIECE_STATES} alphas={$ALPHAS} pop=$POP gens=$GENS reps=$REPS training_sizes=$SIZES test=N${TEST_MIN}..N${TEST_MAX} jobs=$JOBS seed_base=$SEED"

make rawmask_ga rawmask_replay >> "$LOG" 2>&1

# ---- training phase (sequential: each run uses all cores via OpenMP) ----
echo "run,config,piece,mode,states,rep,seed,generations_run,max_generations,early_exit,best_fitness,train_seconds,seconds_per_generation,alpha" > "$TRAIN_CSV"

train_one() {
    local run=$1 config=$2 s=$3 piece=$4 mode=$5 rep=$6 seed=$7 alpha=$8
    local tlog="$OUTDIR/train_${run}.log"
    # rawmask_ga adds _A<alpha> (printf %g) to file names when alpha != 1
    local atag=""
    [ "$alpha" != "1" ] && atag="_A${alpha}"
    local suffix="${piece}_${mode}${atag}_P${POP}_G${GENS}_S${s}_sizes${SIZS}.txt"
    # clear leftovers so a stale file from an earlier run is never picked up
    rm -f "rawmask_chromosome_${suffix}" "rawmask_best_chromosome_${suffix}"

    log "Training $run (seed=$seed) ..."
    local t0 t1 secs
    t0=$(now)
    ./rawmask_ga "$POP" "$GENS" "$s" "$SIZES" "$piece" "$mode" "$seed" "$alpha" > "$tlog" 2>&1
    t1=$(now)
    secs=$(elapsed "$t0" "$t1")

    local res gens_run early best spg
    res=$(grep '^RESULT' "$tlog")
    gens_run=$(echo "$res" | sed -E 's/.*generations_run=([0-9]+).*/\1/')
    early=$(echo "$res" | sed -E 's/.*early_exit=([0-9]+).*/\1/')
    best=$(grep '^Generation [0-9]*: best=' "$tlog" | tail -1 | sed -E 's/.*best=([0-9.]+).*/\1/')
    spg=$(awk -v t="$secs" -v g="$gens_run" 'BEGIN { printf "%.4f", (g > 0 ? t / g : 0) }')
    log "  done in ${secs}s (${spg}s/gen): $(grep -E 'Solved|Finished' "$tlog" | head -1)"
    if [ "$early" = "1" ]; then
        log "  EARLY EXIT: $run solved every start of every training size after $gens_run generations"
    fi
    echo "$run,$config,$piece,$mode,$s,$rep,$seed,$gens_run,$GENS,$([ "$early" = 1 ] && echo true || echo false),$best,$secs,$spg,$alpha" >> "$TRAIN_CSV"

    local src
    if [ "$early" = "1" ]; then src="rawmask_chromosome_${suffix}"
    else src="rawmask_best_chromosome_${suffix}"; fi
    if [ -f "$src" ]; then
        mv "$src" "$OUTDIR/chrom_${run}.txt"
    else
        log "ERROR: no chromosome file ($src) produced for $run"; exit 1
    fi
}

CONFIGS=""
RUNS=""
RUN=0
m=warnsdorf
TOTAL_RUNS=$(( $(echo $PIECE_STATES | wc -w) * $(echo $ALPHAS | wc -w) * REPS ))
TRAIN_T0=$(now)
for ps in $PIECE_STATES; do
    p=${ps%%:*}; s=${ps##*:}
    for a in $ALPHAS; do
        a=$(printf "%g" "$a")   # same formatting rawmask_ga uses in file names
        config="${p}_${m}_S${s}_A${a}"
        CONFIGS="$CONFIGS $config"
        for rep in $(seq 1 "$REPS"); do
            run=$(printf "%s_R%02d" "$config" "$rep")
            log "---- training run $((RUN + 1))/$TOTAL_RUNS ----"
            train_one "$run" "$config" "$s" "$p" "$m" "$rep" $((SEED + RUN)) "$a"
            RUN=$((RUN + 1))
            RUNS="$RUNS $run"
        done
    done
done
CONFIGS=${CONFIGS# }
RUNS=${RUNS# }

N_EARLY=$(awk -F, 'NR > 1 && $10 == "true"' "$TRAIN_CSV" | wc -l | tr -d ' ')
log "Training finished in $(elapsed "$TRAIN_T0" "$(now)")s: $N_EARLY of $RUN runs hit the early-exit condition; the rest ran all $GENS generations"

# ---- testing phase (parallel across replay processes, single-threaded) ----
log "Testing $RUN chromosomes exhaustively on N=${TEST_MIN}..${TEST_MAX}"
TEST_T0=$(now)

for run in $RUNS; do
    for N in $(seq "$TEST_MIN" "$TEST_MAX"); do
        while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do sleep 0.2; done
        ./rawmask_replay "$OUTDIR/chrom_${run}.txt" "$N" \
            > "$OUTDIR/raw_${run}_N${N}.txt" 2>&1 &
    done
done
wait
log "Testing finished in $(elapsed "$TEST_T0" "$(now)")s, aggregating"

echo "run,config,rep,N,total_starts,solved,solved_pct,best,best_pct,avg_M,avg_pct,generations_run,early_exit,train_seconds,alpha" > "$CSV"
MISSING=0
for run in $RUNS; do
    meta=$(awk -F, -v r="$run" '$1 == r { print $2 "," $6 "," $8 "," $10 "," $12 "," $14 }' "$TRAIN_CSV")
    IFS=, read -r config rep gens_run early tsecs alpha <<< "$meta"
    for N in $(seq "$TEST_MIN" "$TEST_MAX"); do
        raw="$OUTDIR/raw_${run}_N${N}.txt"
        if ! grep -q '^EXHAUSTIVE' "$raw"; then
            log "WARNING: no EXHAUSTIVE line for $run N=$N (kept $raw)"
            MISSING=$((MISSING + 1)); continue
        fi
        awk -v run="$run" -v cfg="$config" -v rep="$rep" -v g="$gens_run" -v e="$early" -v ts="$tsecs" -v al="$alpha" '/^EXHAUSTIVE/ {
            for (i = 2; i <= NF; i++) { split($i, a, "="); v[a[1]] = a[2] }
            printf "%s,%s,%d,%d,%d,%d,%.2f,%d,%.2f,%.2f,%.2f,%d,%s,%s,%s\n",
                run, cfg, rep, v["N"], v["total"], v["solved"],
                100*v["solved"]/v["total"], v["best"],
                100*v["best"]/v["total"], v["avg"], 100*v["avg"]/v["total"], g, e, ts, al
        }' "$raw" >> "$CSV"
        rm -f "$raw"
    done
done
if [ "$MISSING" -gt 0 ]; then log "WARNING: $MISSING (run, N) results missing from $CSV"; fi

# ---- aggregation ----
# shared awk helpers: running mean / sample sd / min / max per key
STATS_AWK='
function acc(k, x) {
    n[k]++; s[k] += x; ss[k] += x * x
    if (!(k in mn) || x < mn[k]) mn[k] = x
    if (!(k in mx) || x > mx[k]) mx[k] = x
}
function mean(k) { return n[k] ? s[k] / n[k] : 0 }
function sd(k,   v) {
    if (n[k] < 2) return 0
    v = (ss[k] - s[k] * s[k] / n[k]) / (n[k] - 1)
    return v > 0 ? sqrt(v) : 0
}
function row(k) { return sprintf("%.4f,%.4f,%.4f,%.4f", mean(k), sd(k), mn[k], mx[k]) }
'

# per run: average its scores over all test sizes
awk -F, -v nmax="$TEST_MAX" '
    NR == FNR { if (FNR > 1) { seed[$1] = $7; tsec[$1] = $12; spg[$1] = $13; bf[$1] = $11; alp[$1] = $14 } next }
    FNR == 1 { next }
    {
        r = $1
        if (!(r in cnt)) { order[++nr] = r; cfg[r] = $2; rep[r] = $3; g[r] = $12; e[r] = $13 }
        cnt[r]++; sol[r] += $7; cov[r] += $11; bst[r] += $9
        if ($4 == nmax) smax[r] = $7
    }
    END {
        print "run,config,rep,seed,generations_run,early_exit,best_train_fitness,train_seconds,seconds_per_generation,n_test_sizes,mean_solved_pct,mean_cover_pct,mean_best_pct,solved_pct_at_Nmax,alpha"
        for (i = 1; i <= nr; i++) {
            r = order[i]
            printf "%s,%s,%d,%s,%d,%s,%s,%s,%s,%d,%.4f,%.4f,%.4f,%s,%s\n",
                r, cfg[r], rep[r], seed[r], g[r], e[r], bf[r], tsec[r], spg[r], cnt[r],
                sol[r] / cnt[r], cov[r] / cnt[r], bst[r] / cnt[r],
                (r in smax ? smax[r] : ""), alp[r]
        }
    }' "$TRAIN_CSV" "$CSV" > "$RUNS_CSV"

# per config: statistics over the REPS runs
awk -F, "$STATS_AWK"'
    FNR == 1 { next }
    {
        c = $2
        if (!(c in seen)) { seen[c] = 1; order[++nc] = c }
        runs[c]++; if ($6 == "true") early[c]++
        acc(c SUBSEP "sol", $11); acc(c SUBSEP "cov", $12); acc(c SUBSEP "bst", $13)
        if ($14 != "") acc(c SUBSEP "smax", $14)
        acc(c SUBSEP "gens", $5); acc(c SUBSEP "tsec", $8); acc(c SUBSEP "spg", $9)
    }
    END {
        h = "config,n_runs,n_early_exit"
        split("mean_solved_pct mean_cover_pct mean_best_pct solved_pct_at_Nmax generations_run train_seconds seconds_per_generation", nm, " ")
        for (i = 1; i <= 7; i++) h = h "," nm[i] "_mean," nm[i] "_sd," nm[i] "_min," nm[i] "_max"
        print h
        split("sol cov bst smax gens tsec spg", f, " ")
        for (i = 1; i <= nc; i++) {
            c = order[i]; line = c "," runs[c] "," early[c] + 0
            for (j = 1; j <= 7; j++) line = line "," row(c SUBSEP f[j])
            print line
        }
    }' "$RUNS_CSV" > "$CONF_CSV"

# per (config, N): statistics over the REPS runs
awk -F, "$STATS_AWK"'
    FNR == 1 { next }
    {
        k = $2 "," $4
        if (!(k in seen)) { seen[k] = 1; order[++nk] = k }
        acc(k SUBSEP "sol", $7); acc(k SUBSEP "cov", $11); acc(k SUBSEP "bst", $9)
    }
    END {
        print "config,N,n_runs,solved_pct_mean,solved_pct_sd,solved_pct_min,solved_pct_max,avg_pct_mean,avg_pct_sd,avg_pct_min,avg_pct_max,best_pct_mean,best_pct_sd,best_pct_min,best_pct_max"
        for (i = 1; i <= nk; i++) {
            k = order[i]
            print k "," n[k SUBSEP "sol"] "," row(k SUBSEP "sol") "," row(k SUBSEP "cov") "," row(k SUBSEP "bst")
        }
    }' "$CSV" > "$BYN_CSV"

# ---- summary table ----
{
    echo ""
    echo "==== SUMMARY (exhaustive starts, N=${TEST_MIN}..${TEST_MAX}; mean ± sd over runs) ===="
    printf "%-28s %5s %6s %18s %18s %18s %16s\n" \
        "config" "runs" "early" "mean_solved%" "mean_cover%" "solved%@N=${TEST_MAX}" "train_s"
    awk -F, 'NR > 1 {
        # columns: 4..7 solved, 8..11 cover, 16..19 smax, 24..27 train_seconds
        printf "%-28s %5d %6d %8.2f ± %-7.2f %8.2f ± %-7.2f %8.2f ± %-7.2f %7.1f ± %-6.1f\n",
            $1, $2, $3, $4, $5, $8, $9, $16, $17, $24, $25
    }' "$CONF_CSV"
    echo "(early = runs that reached fitness 1.0: full tours from every start on every training size)"
} | tee -a "$LOG"

log "All done. Raw per-run data: $CSV; per-run: $RUNS_CSV; per-config: $CONF_CSV; per-N: $BYN_CSV"
