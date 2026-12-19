// this is the move mask - the main experiment of the paper.
// it is called rawmask because it was an ablation, and
// it is kept as is in the source code.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rawmask_common.h"

#define MAXS 16

static int S, INITIAL_STATE;
static unsigned char ACTION[MAXS][NUM_MASKS], NEXT[MAXS][NUM_MASKS];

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
    if (!have_piece || S < 1 || S > MAXS || masks != NUM_MASKS) {
        fprintf(stderr, "Bad header in %s\n", fname); fclose(f); return -1;
    }
    int s, m, a, n;
    while (fscanf(f, "%d %d %d %d", &s, &m, &a, &n) == 4)
        if (s >= 0 && s < S && m >= 0 && m < NUM_MASKS) { ACTION[s][m] = a; NEXT[s][m] = n; }
    fclose(f);
    return 0;
}

typedef struct {
    long decisions, agree, unique_dec, unique_agree;
    double base_sum, unique_base_sum;
} Counts;

static inline int degree(int N, int row, int col, const unsigned char *vis) {
    int d = 0;
    for (int m = 0; m < NUM_MOVES; m++) {
        int nr = row + MOVE_DR[m], nc = col + MOVE_DC[m];
        if (nr >= 0 && nr < N && nc >= 0 && nc < N && !vis[nr * N + nc]) d++;
    }
    return d;
}

static void walk(int N, int start, unsigned char *vis, Counts *c) {
    int total = N * N;
    memset(vis, 0, total);
    int pos = start, state = INITIAL_STATE, M = 1;
    vis[pos] = 1;
    while (M < total) {
        int row = pos / N, col = pos % N;
        unsigned mask = 0;
        int target[NUM_MOVES];
        for (int m = 0; m < NUM_MOVES; m++) {
            int nr = row + MOVE_DR[m], nc = col + MOVE_DC[m];
            if (nr >= 0 && nr < N && nc >= 0 && nc < N) {
                int np = nr * N + nc;
                if (!vis[np]) { mask |= 1u << m; target[m] = np; }
            }
        }
        int k = __builtin_popcount(mask);
        if (k == 0) break;

        int action = ACTION[state][mask];
        int rank = action < k ? action : k - 1;
        int chosen = nth_move(mask, rank);

        if (k >= 2) {
            int deg[NUM_MOVES], dmin = 1 << 30;
            for (int m = 0; m < NUM_MOVES; m++) {
                if (!(mask >> m & 1)) continue;
                deg[m] = degree(N, target[m] / N, target[m] % N, vis);
                if (deg[m] < dmin) dmin = deg[m];
            }
            int tied = 0;
            for (int m = 0; m < NUM_MOVES; m++)
                if ((mask >> m & 1) && deg[m] == dmin) tied++;
            int ok = deg[chosen] == dmin;
            c->decisions++;
            c->agree += ok;
            c->base_sum += (double)tied / k;
            if (tied == 1) {
                c->unique_dec++;
                c->unique_agree += ok;
                c->unique_base_sum += 1.0 / k;
            }
        }

        pos = target[chosen];
        vis[pos] = 1;
        state = NEXT[state][mask];
        M++;
    }
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s <chromosome_file> <Nmin> <Nmax>\n", argv[0]);
        return 1;
    }
    if (load_chromosome(argv[1])) return 1;
    int nmin = atoi(argv[2]), nmax = atoi(argv[3]);
    if (nmin < 4 || nmax < nmin) { fprintf(stderr, "bad N range\n"); return 1; }

    unsigned char *vis = malloc((size_t)nmax * nmax);
    for (int N = nmin; N <= nmax; N++) {
        Counts c = {0};
        for (int st = 0; st < N * N; st++) walk(N, st, vis, &c);
        printf("AGREE N=%d decisions=%ld agree=%ld baseline_sum=%.6f "
               "unique_decisions=%ld unique_agree=%ld unique_baseline_sum=%.6f\n",
               N, c.decisions, c.agree, c.base_sum, c.unique_dec, c.unique_agree,
               c.unique_base_sum);
        fflush(stdout);
    }
    free(vis);
    return 0;
}
