// this is the move mask - the main experiment of the paper.
// it is called rawmask because it was an ablation, and
// it is kept as is in the source code.

#include <omp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rawmask_common.h"

#define MAXS 16
#define MAXN 128
#define KMAXMAX 16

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

static inline int eff_rank(int action, unsigned mask) {
    int k = __builtin_popcount(mask);
    return action < k ? action : k - 1;
}

static int walk(int N, int start, int state0, unsigned char *vis, int *path, int *st) {
    int total = N * N, target[NUM_MOVES];
    memset(vis, 0, total);
    int pos = start, state = state0, M = 1;
    vis[pos] = 1;
    path[0] = pos;
    while (M < total) {
        int row = pos / N, col = pos % N;
        unsigned mask = 0;
        for (int m = 0; m < NUM_MOVES; m++) {
            int nr = row + MOVE_DR[m], nc = col + MOVE_DC[m];
            if (nr >= 0 && nr < N && nc >= 0 && nc < N && !vis[nr * N + nc]) {
                mask |= 1u << m; target[m] = nr * N + nc;
            }
        }
        if (!mask) break;
        if (st) st[M - 1] = state;
        pos = target[nth_move(mask, eff_rank(ACTION[state][mask], mask))];
        vis[pos] = 1;
        path[M] = pos;
        state = NEXT[state][mask];
        M++;
    }
    if (st) st[M - 1] = state;
    return M;
}

typedef struct { long starts, reached, peel, match, tour_starts, tour_peel, tour_match; long off[KMAXMAX + 1][KMAXMAX + 1]; } Cnt;

int main(int argc, char **argv) {
    if (argc < 5) {
        fprintf(stderr, "Usage: %s <chrom> <Nmin> <Nmax> <out.csv> [KMAX]\n"
                        "       %s <chrom> path <N> <start> <out.csv>\n", argv[0], argv[0]);
        return 1;
    }
    if (load_chromosome(argv[1])) return 1;

    if (!strcmp(argv[2], "path")) {
        if (argc < 6) { fprintf(stderr, "path mode needs N start out.csv\n"); return 1; }
        int N = atoi(argv[3]), start = atoi(argv[4]);
        unsigned char *vis = malloc(N * N);
        int *path = malloc(sizeof(int) * N * N), *st = malloc(sizeof(int) * N * N);
        int M = walk(N, start, INITIAL_STATE, vis, path, st);
        FILE *o = fopen(argv[5], "w");
        fprintf(o, "step,row,col,state\n");
        for (int i = 0; i < M; i++) fprintf(o, "%d,%d,%d,%d\n", i, path[i] / N, path[i] % N, st[i]);
        fclose(o);
        printf("N=%d start=%d visited %d of %d\n", N, start, M, N * N);
        return 0;
    }

    int nmin = atoi(argv[2]), nmax = atoi(argv[3]);
    int kmax = argc > 5 ? atoi(argv[5]) : 8;
    if (kmax > KMAXMAX) kmax = KMAXMAX;
    if (nmax > MAXN) nmax = MAXN;
    FILE *o = fopen(argv[4], "w");
    if (!o) { fprintf(stderr, "Cannot write %s\n", argv[4]); return 1; }
    fprintf(o, "N,k,starts,reached,peel,match,tour_starts,tour_peel,tour_match,top_offset,top_offset_count\n");

    for (int N = nmin; N <= nmax; N++) {
        Cnt cnt[KMAXMAX + 1];
        memset(cnt, 0, sizeof(cnt));
        #pragma omp parallel
        {
            Cnt loc[KMAXMAX + 1];
            memset(loc, 0, sizeof(loc));
            unsigned char *vis = malloc(N * N), *vis2 = malloc(N * N);
            int *path = malloc(sizeof(int) * N * N), *st = malloc(sizeof(int) * N * N);
            int *path2 = malloc(sizeof(int) * N * N);
            unsigned char *seen = malloc(N * N);
            #pragma omp for schedule(dynamic, 16)
            for (int start = 0; start < N * N; start++) {
                int M = walk(N, start, INITIAL_STATE, vis, path, st);
                int tour = (M == N * N);
                for (int k = 1; k <= kmax && k < N; k++) {
                    int n = N - k, t = N * N - n * n;
                    Cnt *c = &loc[k];
                    c->starts++;
                    if (tour) c->tour_starts++;
                    if (M <= t) continue;
                    c->reached++;
                    memset(seen, 0, N * N);
                    for (int i = 0; i < t; i++) seen[path[i]] = 1;
                    int r0 = N, r1 = -1, c0 = N, c1 = -1;
                    for (int p = 0; p < N * N; p++) if (!seen[p]) {
                        int r = p / N, cc = p % N;
                        if (r < r0) r0 = r; if (r > r1) r1 = r;
                        if (cc < c0) c0 = cc; if (cc > c1) c1 = cc;
                    }
                    if (r1 - r0 + 1 != n || c1 - c0 + 1 != n) continue;
                    c->peel++;
                    if (tour) c->tour_peel++;
                    c->off[r0][c0]++;
                    int sp = (path[t] / N - r0) * n + (path[t] % N - c0);
                    int M2 = walk(n, sp, st[t - 1], vis2, path2, NULL);
                    int ok = (M2 == M - t);
                    for (int i = 0; ok && i < M2; i++) {
                        int p = path[t + i];
                        if ((p / N - r0) * n + (p % N - c0) != path2[i]) ok = 0;
                    }
                    if (ok) { c->match++; if (tour) c->tour_match++; }
                }
            }
            #pragma omp critical
            for (int k = 1; k <= kmax; k++) {
                cnt[k].starts += loc[k].starts; cnt[k].reached += loc[k].reached;
                cnt[k].peel += loc[k].peel; cnt[k].match += loc[k].match;
                cnt[k].tour_starts += loc[k].tour_starts; cnt[k].tour_peel += loc[k].tour_peel;
                cnt[k].tour_match += loc[k].tour_match;
                for (int a = 0; a <= KMAXMAX; a++) for (int b = 0; b <= KMAXMAX; b++) cnt[k].off[a][b] += loc[k].off[a][b];
            }
            free(vis); free(vis2); free(path); free(st); free(path2); free(seen);
        }
        for (int k = 1; k <= kmax && k < N; k++) {
            int ba = 0, bb = 0;
            for (int a = 0; a <= k; a++) for (int b = 0; b <= k; b++)
                if (cnt[k].off[a][b] > cnt[k].off[ba][bb]) { ba = a; bb = b; }
            fprintf(o, "%d,%d,%ld,%ld,%ld,%ld,%ld,%ld,%ld,%d:%d,%ld\n", N, k, cnt[k].starts, cnt[k].reached,
                    cnt[k].peel, cnt[k].match, cnt[k].tour_starts, cnt[k].tour_peel, cnt[k].tour_match,
                    ba, bb, cnt[k].off[ba][bb]);
        }
    }
    fclose(o);
    return 0;
}
