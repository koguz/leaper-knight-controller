// Even though this is called canonical, it's the initial version.
// The new one, without reductions, produce much better results...

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "canonical_common.h"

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
    int classes = 0;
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
        } else if (strcmp(key, "states") == 0) {
            S = atoi(val);
        } else if (strcmp(key, "classes") == 0) {
            classes = atoi(val);
        } else if (strcmp(key, "initial_state") == 0) {
            INITIAL_STATE = atoi(val);
        }
    }
    if (S < 1 || classes != NUM_CLASSES) {
        fprintf(stderr, "Inconsistent header (states=%d classes=%d expected %d)\n",
                S, classes, NUM_CLASSES);
        fclose(f);
        return -1;
    }

    GENES = malloc(sizeof(Gene) * NUM_CLASSES * S);
    int s, cls, action, next_state;
    while (fscanf(f, "%d %d %d %d", &s, &cls, &action, &next_state) == 4) {
        if (s < 0 || s >= S || cls < 0 || cls >= NUM_CLASSES) continue;
        GENES[s * NUM_CLASSES + cls].action = (unsigned char)action;
        GENES[s * NUM_CLASSES + cls].next_state = (unsigned char)next_state;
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
    int frame = select_frame(N, row, col);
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

        Gene g = GENES[state * NUM_CLASSES + (int)LK_CLASS[mask]];
        int rank = g.action;
        if (rank >= k) rank = k - 1;

        int next_pos = target[decode_action(mask, rank, frame)];
        visited[next_pos] = 1;
        M++;
        pos = next_pos;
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
