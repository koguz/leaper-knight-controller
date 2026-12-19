// this is the move mask - the main experiment of the paper.
// it is called rawmask because it was an ablation, and
// it is kept as is in the source code.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rawmask_common.h"

typedef struct {
    unsigned char action;
    unsigned char next_state;
} Gene;

static int S;
static Gene *GENES;
static int INITIAL_STATE;

static int load_chromosome(const char *fname) {
    FILE *f = fopen(fname, "r");
    if (!f) { fprintf(stderr, "Cannot open %s\n", fname); return -1; }

    char key[64], val[64];
    int masks = 0, have_piece = 0;
    S = 0;
    INITIAL_STATE = 0;

    for (int i = 0; i < 5; i++) {
        if (fscanf(f, "%63s %63s", key, val) != 2) {
            fprintf(stderr, "Bad header in %s\n", fname); fclose(f); return -1;
        }
        if (strcmp(key, "piece") == 0) {
            if (set_piece(val) != 0) {
                fprintf(stderr, "Unknown piece '%s'\n", val); fclose(f); return -1;
            }
            have_piece = 1;
        } else if (strcmp(key, "states") == 0) {
            S = atoi(val);
        } else if (strcmp(key, "masks") == 0) {
            masks = atoi(val);
        } else if (strcmp(key, "initial_state") == 0) {
            INITIAL_STATE = atoi(val);
        }
    }
    if (!have_piece || S < 1 || masks != NUM_MASKS) {
        fprintf(stderr, "Inconsistent header (piece=%s states=%d masks=%d expected %d)\n",
                have_piece ? PIECE : "?", S, masks, NUM_MASKS);
        fclose(f);
        return -1;
    }

    GENES = calloc((size_t)NUM_MASKS * S, sizeof(Gene));
    int s, mask, action, next_state;
    while (fscanf(f, "%d %d %d %d", &s, &mask, &action, &next_state) == 4) {
        if (s < 0 || s >= S || mask < 0 || mask >= NUM_MASKS) continue;
        GENES[s * NUM_MASKS + mask].action = (unsigned char)action;
        GENES[s * NUM_MASKS + mask].next_state = (unsigned char)next_state;
    }
    fclose(f);
    return 0;
}

static int simulate(int N, int start_pos, unsigned char *visited) {
    int total = N * N;
    memset(visited, 0, total);

    int pos = start_pos;
    int row = pos / N, col = pos % N;
    visited[pos] = 1;
    int state = INITIAL_STATE;
    int M = 1;

    while (M < total) {
        unsigned int mask = 0;
        int target[NUM_MOVES];
        for (int m = 0; m < NUM_MOVES; m++) {
            int nr = row + MOVE_DR[m];
            int nc = col + MOVE_DC[m];
            if (nr >= 0 && nr < N && nc >= 0 && nc < N) {
                int np = nr * N + nc;
                if (!visited[np]) {
                    mask |= (1u << m);
                    target[m] = np;
                }
            }
        }

        int k = __builtin_popcount(mask);
        if (k == 0) break;

        Gene g = GENES[state * NUM_MASKS + (int)mask];
        int rank = g.action < k ? g.action : k - 1;

        pos = target[nth_move(mask, rank)];
        visited[pos] = 1;
        M++;
        row = pos / N;
        col = pos % N;
        state = g.next_state;
    }

    return M;
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "Usage: %s <chromosome_file> <N>\n", argv[0]);
        return 1;
    }

    if (load_chromosome(argv[1]) != 0) return 1;

    int N = atoi(argv[2]);
    if (N < 4) { fprintf(stderr, "N must be >= 4\n"); return 1; }
    int total = N * N;

    unsigned char *visited = malloc(total);
    long sum_M = 0;
    int best = 0, solved = 0;

    for (int start = 0; start < total; start++) {
        int M = simulate(N, start, visited);
        sum_M += M;
        if (M > best) best = M;
        if (M == total) solved++;
    }

    printf("EXHAUSTIVE N=%d total=%d solved=%d best=%d avg=%.2f\n",
           N, total, solved, best, (double)sum_M / (double)total);

    free(visited);
    free(GENES);
    return 0;
}
