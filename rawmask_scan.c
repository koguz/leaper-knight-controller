// this is the move mask - the main experiment of the paper.
// it is called rawmask because it was an ablation, and
// it is kept as is in the source code.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <omp.h>

#include "rawmask_common.h"

typedef struct { unsigned char action, next_state; } Gene;
static int S, INITIAL_STATE;
static Gene *GENES;

static int load_chromosome(const char *fname) {
    FILE *f = fopen(fname, "r");
    if (!f) { fprintf(stderr, "Cannot open %s\n", fname); return -1; }
    char key[64], val[64];
    int masks = 0, have_piece = 0;
    for (int i = 0; i < 5; i++) {
        if (fscanf(f, "%63s %63s", key, val) != 2) { fclose(f); return -1; }
        if (!strcmp(key, "piece")) { if (set_piece(val)) { fclose(f); return -1; } have_piece = 1; }
        else if (!strcmp(key, "states")) S = atoi(val);
        else if (!strcmp(key, "masks")) masks = atoi(val);
        else if (!strcmp(key, "initial_state")) INITIAL_STATE = atoi(val);
    }
    if (!have_piece || S < 1 || masks != NUM_MASKS) { fclose(f); return -1; }
    GENES = calloc((size_t)NUM_MASKS * S, sizeof(Gene));
    int s, m, a, n;
    while (fscanf(f, "%d %d %d %d", &s, &m, &a, &n) == 4)
        if (s >= 0 && s < S && m >= 0 && m < NUM_MASKS) {
            GENES[s * NUM_MASKS + m].action = (unsigned char)a;
            GENES[s * NUM_MASKS + m].next_state = (unsigned char)n;
        }
    fclose(f);
    return 0;
}

/* padded-board walk; if path != NULL, records unpadded (r,c) indices */
static int walk(int N, int W, int pad, const int *off, const unsigned char *tmpl,
                unsigned char *vis, int r0, int c0, int *path) {
    int total = N * N;
    memcpy(vis, tmpl, (size_t)W * W);
    int pos = (r0 + pad) * W + (c0 + pad);
    vis[pos] = 1;
    if (path) path[0] = r0 * N + c0;
    int state = INITIAL_STATE, M = 1;
    while (M < total) {
        unsigned mask = 0;
        for (int m = 0; m < NUM_MOVES; m++) mask |= (unsigned)(vis[pos + off[m]] == 0) << m;
        int k = __builtin_popcount(mask);
        if (k == 0) break;
        Gene g = GENES[state * NUM_MASKS + (int)mask];
        int rank = g.action < k ? g.action : k - 1;
        pos += off[nth_move(mask, rank)];
        vis[pos] = 1;
        if (path) path[M] = (pos / W - pad) * N + (pos % W - pad);
        M++;
        state = g.next_state;
    }
    return M;
}

static int verify(int N, const int *path) {
    int total = N * N;
    unsigned char *seen = calloc((size_t)total, 1);
    int ok = 1;
    for (int i = 0; i < total && ok; i++) {
        int p = path[i];
        if (p < 0 || p >= total || seen[p]) ok = 0;
        else seen[p] = 1;
        if (ok && i > 0) {
            int dr = p / N - path[i - 1] / N, dc = p % N - path[i - 1] % N, legal = 0;
            for (int m = 0; m < NUM_MOVES; m++)
                if (dr == MOVE_DR[m] && dc == MOVE_DC[m]) legal = 1;
            if (!legal) ok = 0;
        }
    }
    free(seen);
    return ok;
}

int main(int argc, char **argv) {
    if (argc < 4) { fprintf(stderr, "Usage: %s chrom Nmin Nmax [max_starts]\n", argv[0]); return 1; }
    if (load_chromosome(argv[1])) { fprintf(stderr, "bad chromosome\n"); return 1; }
    int Nmin = atoi(argv[2]), Nmax = atoi(argv[3]);
    long max_starts = argc > 4 ? atol(argv[4]) : 0;

    int pad = 0;
    for (int m = 0; m < NUM_MOVES; m++) {
        if (abs(MOVE_DR[m]) > pad) pad = abs(MOVE_DR[m]);
        if (abs(MOVE_DC[m]) > pad) pad = abs(MOVE_DC[m]);
    }
    int nth = omp_get_max_threads();

    for (int N = Nmin; N <= Nmax; N++) {
        double t0 = omp_get_wtime();
        int total = N * N, W = N + 2 * pad;
        long limit = (max_starts > 0 && max_starts < total) ? max_starts : total;
        int off[NUM_MOVES];
        for (int m = 0; m < NUM_MOVES; m++) off[m] = MOVE_DR[m] * W + MOVE_DC[m];
        unsigned char *tmpl = malloc((size_t)W * W);
        memset(tmpl, 1, (size_t)W * W);
        for (int r = 0; r < N; r++) memset(tmpl + (r + pad) * W + pad, 0, (size_t)N);

        /* fixed pseudo-random visiting order of starts (Fisher-Yates) */
        int *order = malloc(sizeof(int) * total);
        for (int i = 0; i < total; i++) order[i] = i;
        unsigned x = 0x9E3779B9u ^ (unsigned)N;
        for (int i = total - 1; i > 0; i--) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            int j = (int)(x % (unsigned)(i + 1)), t = order[i]; order[i] = order[j]; order[j] = t;
        }

        volatile int found_flag = 0;
        long found_idx = -1, tried = 0;
        int best = 0;
        #pragma omp parallel num_threads(nth)
        {
            unsigned char *vis = malloc((size_t)W * W);
            int lbest = 0; long ltried = 0;
            #pragma omp for schedule(dynamic, 1)
            for (long i = 0; i < limit; i++) {
                if (found_flag) continue;
                int s = order[i];
                int M = walk(N, W, pad, off, tmpl, vis, s / N, s % N, NULL);
                ltried++;
                if (M > lbest) lbest = M;
                if (M == total) {
                    #pragma omp critical
                    { if (found_idx < 0 || i < found_idx) found_idx = i; found_flag = 1; }
                }
            }
            #pragma omp critical
            { tried += ltried; if (lbest > best) best = lbest; }
            free(vis);
        }

        int verified = 0, sr = -1, scol = -1;
        if (found_idx >= 0) {
            int s = order[found_idx];
            sr = s / N; scol = s % N;
            int *path = malloc(sizeof(int) * total);
            unsigned char *vis = malloc((size_t)W * W);
            int M = walk(N, W, pad, off, tmpl, vis, sr, scol, path);
            verified = (M == total) && verify(N, path);
            free(path); free(vis);
        }
        printf("SCAN N=%d found=%d start=%d,%d tried=%ld verified=%d best=%d/%d secs=%.2f\n",
               N, found_idx >= 0, sr, scol, tried, verified, best, total, omp_get_wtime() - t0);
        fflush(stdout);
        free(order); free(tmpl);
    }
    free(GENES);
    return 0;
}
