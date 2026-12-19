// Even though this is called canonical, it's the initial version.
// The new one, without reductions, produce much better results...

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <omp.h>

#include "canonical_common.h"

#define MAX_SIZES 16

typedef struct {
    unsigned char action;
    unsigned char next_state;
} Gene;

typedef struct {
    Gene *genes;
    int initial_state;
    double fitness;
    double *avg_frac;
    double *gene_score;
    long *gene_usage;
    unsigned long long hash;
    int evaluated;
} Chromosome;

static int SIZES[MAX_SIZES];
static int NUM_SIZES_USED;
static int MAX_TOTAL;
static int S;
static int POP_SIZE;
static int GENERATIONS;
static int WMODE;
static double ALPHA = 1.0;
static double MUTATION_RATE = 0.01;
static int TOURNAMENT_SIZE = 3;

static const double CROSSOVER_BIAS = 0.75;
static const int STAGNATION_LIMIT = 25;
static const double HYPERMUTATION_FACTOR = 5.0;

static unsigned int g_rng_state;

static uint8_t K_OF[256];
static uint8_t DECODE[8][256][8];
static double WFACTOR[NUM_MOVES + 1];

typedef struct {
    int N;
    int total;
    int padded_total;
    int off[NUM_MOVES];
    unsigned char *tmpl;
    int *start_pos;
    unsigned char *frame;
} SizeCtx;

static SizeCtx SCTX[MAX_SIZES];
static int MAX_PADDED;

typedef struct {
    unsigned char *visited;
    int *path_idx;
    unsigned char *path_w;
} Scratch;

static inline unsigned int xorshift32(unsigned int *state) {
    unsigned int x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = x;
    return x;
}

static inline int rand_range(unsigned int *state, int n) {
    if (n <= 1) return 0;
    return (int)(xorshift32(state) % (unsigned int)n);
}

static inline double rand_unit(unsigned int *state) {
    return (double)(xorshift32(state) & 0xFFFFFF) / (double)0x1000000;
}

static Chromosome *alloc_chromosome(void) {
    Chromosome *c = malloc(sizeof(Chromosome));
    int gsize = NUM_CLASSES * S;
    c->genes = malloc(sizeof(Gene) * gsize);
    c->avg_frac = calloc(NUM_SIZES_USED, sizeof(double));
    c->gene_score = calloc(gsize, sizeof(double));
    c->gene_usage = calloc(gsize, sizeof(long));
    c->initial_state = 0;
    c->fitness = 0.0;
    c->hash = 0;
    c->evaluated = 0;
    return c;
}

static void free_chromosome(Chromosome *c) {
    free(c->genes);
    free(c->avg_frac);
    free(c->gene_score);
    free(c->gene_usage);
    free(c);
}

static void init_chromosome_random(Chromosome *c, unsigned int *seed) {
    for (int state = 0; state < S; state++) {
        for (int cls = 0; cls < NUM_CLASSES; cls++) {
            int idx = state * NUM_CLASSES + cls;
            int k = CLASS_K[cls];
            c->genes[idx].action = (unsigned char)(k > 0 ? rand_range(seed, k) : 0);
            c->genes[idx].next_state = (unsigned char)rand_range(seed, S);
        }
    }
    c->initial_state = rand_range(seed, S);
}

static void copy_chromosome_evaluated(Chromosome *dst, const Chromosome *src) {
    int gsize = NUM_CLASSES * S;
    memcpy(dst->genes, src->genes, sizeof(Gene) * gsize);
    dst->initial_state = src->initial_state;
    dst->fitness = src->fitness;
    memcpy(dst->avg_frac, src->avg_frac, sizeof(double) * NUM_SIZES_USED);
    memcpy(dst->gene_score, src->gene_score, sizeof(double) * gsize);
    memcpy(dst->gene_usage, src->gene_usage, sizeof(long) * gsize);
    dst->hash = src->hash;
    dst->evaluated = src->evaluated;
}

static unsigned long long hash_chromosome(const Chromosome *c) {
    const unsigned char *p = (const unsigned char *)c->genes;
    size_t n = sizeof(Gene) * NUM_CLASSES * S;
    unsigned long long h = 1469598103934665603ULL; /* FNV-1a */
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    h ^= (unsigned long long)c->initial_state;
    h *= 1099511628211ULL;
    return h;
}

static int chromosomes_equal(const Chromosome *a, const Chromosome *b) {
    return a->initial_state == b->initial_state &&
           memcmp(a->genes, b->genes, sizeof(Gene) * NUM_CLASSES * S) == 0;
}

static void simulate(const Chromosome *c, const SizeCtx *sc, int start,
                     Scratch *scr, int *out_M, int *out_moves) {
    unsigned char *restrict vis = scr->visited;
    int *restrict path_idx = scr->path_idx;
    unsigned char *restrict path_w = scr->path_w;
    memcpy(vis, sc->tmpl, (size_t)sc->padded_total);

    const int o0 = sc->off[0], o1 = sc->off[1], o2 = sc->off[2], o3 = sc->off[3];
    const int o4 = sc->off[4], o5 = sc->off[5], o6 = sc->off[6], o7 = sc->off[7];
    const int nclasses = NUM_CLASSES;
    const int total = sc->total;
    const Gene *genes = c->genes;
    const uint8_t (*dec)[8] = DECODE[sc->frame[start]];

    int pos = sc->start_pos[start];
    vis[pos] = 1;
    int state = c->initial_state;
    int M = 1;
    int moves = 0;

    while (1) {
        unsigned int mask =
            ((unsigned)(vis[pos + o0] == 0)     ) |
            ((unsigned)(vis[pos + o1] == 0) << 1) |
            ((unsigned)(vis[pos + o2] == 0) << 2) |
            ((unsigned)(vis[pos + o3] == 0) << 3) |
            ((unsigned)(vis[pos + o4] == 0) << 4) |
            ((unsigned)(vis[pos + o5] == 0) << 5) |
            ((unsigned)(vis[pos + o6] == 0) << 6) |
            ((unsigned)(vis[pos + o7] == 0) << 7);

        int k = K_OF[mask];
        if (moves > 0) path_w[moves - 1] = (unsigned char)k;
        if (k == 0) break;

        int gene_idx = state * nclasses + (int)LK_CLASS[mask];
        Gene g = genes[gene_idx];
        int chosen = dec[mask][g.action & 7];
        pos += sc->off[chosen];
        path_idx[moves++] = gene_idx;
        vis[pos] = 1;
        M++;
        state = g.next_state;

        if (M == total) {
            path_w[moves - 1] = 1;
            break;
        }
    }

    *out_M = M;
    *out_moves = moves;
}

static void build_tables(void) {
    for (int m = 0; m < 256; m++) K_OF[m] = (uint8_t)__builtin_popcount((unsigned)m);

    for (int t = 0; t < 8; t++) {
        for (int mask = 0; mask < 256; mask++) {
            int k = K_OF[mask];
            for (int r = 0; r < 8; r++) {
                if (k == 0) { DECODE[t][mask][r] = 0; continue; }
                int rank = r < k ? r : k - 1;
                DECODE[t][mask][r] = (uint8_t)decode_action((unsigned)mask, rank, t);
            }
        }
    }

    WFACTOR[0] = 0.0;
    for (int w = 1; w <= NUM_MOVES; w++) {
        double factor = 7.0 / (double)w;
        if (ALPHA != 1.0) factor = pow(factor, ALPHA);
        WFACTOR[w] = factor;
    }

    int pad = 0;
    for (int m = 0; m < NUM_MOVES; m++) {
        if (abs(MOVE_DR[m]) > pad) pad = abs(MOVE_DR[m]);
        if (abs(MOVE_DC[m]) > pad) pad = abs(MOVE_DC[m]);
    }

    MAX_PADDED = 0;
    for (int si = 0; si < NUM_SIZES_USED; si++) {
        SizeCtx *sc = &SCTX[si];
        int N = SIZES[si];
        int W = N + 2 * pad;
        sc->N = N;
        sc->total = N * N;
        sc->padded_total = W * W;
        if (sc->padded_total > MAX_PADDED) MAX_PADDED = sc->padded_total;
        for (int m = 0; m < NUM_MOVES; m++) sc->off[m] = MOVE_DR[m] * W + MOVE_DC[m];

        sc->tmpl = malloc((size_t)W * W);
        memset(sc->tmpl, 1, (size_t)W * W);
        sc->start_pos = malloc(sizeof(int) * N * N);
        sc->frame = malloc((size_t)N * N);
        for (int r = 0; r < N; r++) {
            for (int col = 0; col < N; col++) {
                int p = (r + pad) * W + (col + pad);
                sc->tmpl[p] = 0;
                sc->start_pos[r * N + col] = p;
                sc->frame[r * N + col] = (unsigned char)select_frame(N, r, col);
            }
        }
    }
}

static void free_tables(void) {
    for (int si = 0; si < NUM_SIZES_USED; si++) {
        free(SCTX[si].tmpl);
        free(SCTX[si].start_pos);
        free(SCTX[si].frame);
    }
}

static void alloc_scratch(Scratch *s) {
    s->visited = malloc((size_t)MAX_PADDED);
    s->path_idx = malloc(sizeof(int) * MAX_TOTAL);
    s->path_w = malloc((size_t)MAX_TOTAL);
}

static void free_scratch(Scratch *s) {
    free(s->visited);
    free(s->path_idx);
    free(s->path_w);
}

static void sizes_suffix(char *buf, size_t bufsize) {
    size_t off = 0;
    for (int i = 0; i < NUM_SIZES_USED && off < bufsize; i++) {
        off += (size_t)snprintf(buf + off, bufsize - off, "%s%d",
                                i ? "-" : "", SIZES[i]);
    }
}

static void build_filename(char *buf, size_t bufsize, const char *base) {
    char sizes[128];
    sizes_suffix(sizes, sizeof(sizes));
    char alpha[32] = "";
    if (WMODE && ALPHA != 1.0) snprintf(alpha, sizeof(alpha), "_A%g", ALPHA);
    snprintf(buf, bufsize, "%s_%s_%s%s_P%d_G%d_S%d_sizes%s.txt",
             base, PIECE, WMODE ? "warnsdorf" : "plain", alpha,
             POP_SIZE, GENERATIONS, S, sizes);
}

static void write_chromosome_to_file(const char *fname, const Chromosome *c) {
    FILE *f = fopen(fname, "w");
    if (!f) return;
    fprintf(f, "piece %s\n", PIECE);
    fprintf(f, "states %d\n", S);
    fprintf(f, "classes %d\n", NUM_CLASSES);
    /* single token: canonical_replay reads exactly 5 "key value" lines */
    if (WMODE && ALPHA != 1.0) fprintf(f, "mode warnsdorf_alpha=%g\n", ALPHA);
    else fprintf(f, "mode %s\n", WMODE ? "warnsdorf" : "plain");
    fprintf(f, "initial_state %d\n", c->initial_state);
    for (int s = 0; s < S; s++) {
        for (int cls = 0; cls < NUM_CLASSES; cls++) {
            int idx = s * NUM_CLASSES + cls;
            fprintf(f, "%d %d %d %d\n", s, cls,
                    c->genes[idx].action, c->genes[idx].next_state);
        }
    }
    fclose(f);
}

static void evaluate_chromosome(Chromosome *c, Scratch *scr) {
    int gsize = NUM_CLASSES * S;
    double *restrict gscore = c->gene_score;
    long *restrict gusage = c->gene_usage;

    memset(gscore, 0, gsize * sizeof(double));
    memset(gusage, 0, gsize * sizeof(long));

    double sum_frac[MAX_SIZES] = {0};

    for (int si = 0; si < NUM_SIZES_USED; si++) {
        const SizeCtx *sc = &SCTX[si];
        const int total = sc->total;
        double sum = 0.0;

        for (int start = 0; start < total; start++) {
            int M, moves;
            simulate(c, sc, start, scr, &M, &moves);

            sum += (double)M / (double)total;

            const int *path_idx = scr->path_idx;
            const unsigned char *path_w = scr->path_w;
            if (WMODE) {
                for (int i = 0; i < moves; i++) {
                    double credit = (double)(M - i) / (double)(total - i);
                    gscore[path_idx[i]] += credit * WFACTOR[path_w[i]];
                    gusage[path_idx[i]] += 1;
                }
            } else {
                for (int i = 0; i < moves; i++) {
                    gscore[path_idx[i]] += (double)(M - i) / (double)(total - i);
                    gusage[path_idx[i]] += 1;
                }
            }
        }
        sum_frac[si] = sum;
    }

    double fitness = 0.0;
    for (int si = 0; si < NUM_SIZES_USED; si++) {
        c->avg_frac[si] = sum_frac[si] / (double)(SIZES[si] * SIZES[si]);
        fitness += c->avg_frac[si];
    }
    c->fitness = fitness / (double)NUM_SIZES_USED;
    c->evaluated = 1;
}

static int tournament_select(Chromosome **pop, int pop_size, unsigned int *seed) {
    int best = rand_range(seed, pop_size);
    for (int i = 1; i < TOURNAMENT_SIZE; i++) {
        int cand = rand_range(seed, pop_size);
        if (pop[cand]->fitness > pop[best]->fitness) best = cand;
    }
    return best;
}

static double gene_fitness(const Chromosome *c, int idx) {
    return c->gene_usage[idx] > 0 ? c->gene_score[idx] / (double)c->gene_usage[idx] : 0.0;
}

static void crossover(const Chromosome *a, const Chromosome *b, Chromosome *child, unsigned int *seed) {
    int gsize = NUM_CLASSES * S;
    for (int idx = 0; idx < gsize; idx++) {
        double fa = gene_fitness(a, idx);
        double fb = gene_fitness(b, idx);
        const Chromosome *chosen;
        if (fa > fb) chosen = (rand_unit(seed) < CROSSOVER_BIAS) ? a : b;
        else if (fb > fa) chosen = (rand_unit(seed) < CROSSOVER_BIAS) ? b : a;
        else chosen = (rand_range(seed, 2) == 0) ? a : b;
        child->genes[idx] = chosen->genes[idx];
    }
    child->initial_state = (rand_range(seed, 2) == 0) ? a->initial_state : b->initial_state;
}

static void mutate(Chromosome *c, double rate, unsigned int *seed) {
    int gsize = NUM_CLASSES * S;
    for (int idx = 0; idx < gsize; idx++) {
        if (rand_unit(seed) < rate) {
            int k = CLASS_K[idx % NUM_CLASSES];
            c->genes[idx].next_state = (unsigned char)rand_range(seed, S);
            if (k > 0) c->genes[idx].action = (unsigned char)rand_range(seed, k);
        }
    }
    if (rand_unit(seed) < rate) {
        c->initial_state = rand_range(seed, S);
    }
}// x-men

static int parse_sizes(const char *arg) {
    NUM_SIZES_USED = 0;
    char buf[256];
    strncpy(buf, arg, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    for (char *tok = strtok(buf, ","); tok; tok = strtok(NULL, ",")) {
        int n = atoi(tok);
        if (n < 4 || NUM_SIZES_USED >= MAX_SIZES) return -1;
        SIZES[NUM_SIZES_USED++] = n;
    }
    if (NUM_SIZES_USED == 0) return -1;
    for (int i = 1; i < NUM_SIZES_USED; i++) {
        for (int j = i; j > 0 && SIZES[j] < SIZES[j - 1]; j--) {
            int t = SIZES[j]; SIZES[j] = SIZES[j - 1]; SIZES[j - 1] = t;
        }
    }
    MAX_TOTAL = SIZES[NUM_SIZES_USED - 1] * SIZES[NUM_SIZES_USED - 1];
    return 0;
}

int main(int argc, char **argv) {
    POP_SIZE = argc > 1 ? atoi(argv[1]) : 200;
    GENERATIONS = argc > 2 ? atoi(argv[2]) : 500;
    S = argc > 3 ? atoi(argv[3]) : 2;
    const char *sizes_arg = argc > 4 ? argv[4] : "5,7,11,13,17";
    const char *piece_arg = argc > 5 ? argv[5] : "leaper";
    const char *mode_arg = argc > 6 ? argv[6] : "plain";
    const char *seed_arg = argc > 7 ? argv[7] : NULL;
    if (argc > 8) ALPHA = atof(argv[8]);

    WMODE = strcmp(mode_arg, "warnsdorf") == 0 ? 1 :
            strcmp(mode_arg, "plain") == 0 ? 0 : -1;

    if (POP_SIZE < 2 || GENERATIONS < 1 || S < 1 || WMODE < 0 || ALPHA < 0.0 ||
        parse_sizes(sizes_arg) != 0 || set_piece(piece_arg) != 0) {
        fprintf(stderr, "Usage: %s [pop] [gens] [S] [sizes] [piece] [mode] [seed] [alpha]\n", argv[0]);
        return 1;
    }

    if (seed_arg && strtoul(seed_arg, NULL, 10) != 0) {
        g_rng_state = (unsigned int)strtoul(seed_arg, NULL, 10);
    } else {
        g_rng_state = (unsigned int)time(NULL) ^ 0x9E3779B9u;
    }
    if (g_rng_state == 0) g_rng_state = 1;
    const unsigned int seed_used = g_rng_state;

    char sizes_str[128];
    sizes_suffix(sizes_str, sizeof(sizes_str));
    printf("Canonical GA: piece=%s classes=%d mode=%s pop=%d gens=%d S=%d sizes=%s seed=%u alpha=%g threads=%d\n",
           PIECE, NUM_CLASSES, WMODE ? "warnsdorf" : "plain",
           POP_SIZE, GENERATIONS, S, sizes_str, seed_used, ALPHA, omp_get_max_threads());

    build_tables();

    int nthreads = omp_get_max_threads();
    Scratch *scratch = malloc(sizeof(Scratch) * nthreads);
    for (int t = 0; t < nthreads; t++) alloc_scratch(&scratch[t]);

    Chromosome **pop = malloc(sizeof(Chromosome *) * POP_SIZE);
    Chromosome **next_pop = malloc(sizeof(Chromosome *) * POP_SIZE);
    for (int i = 0; i < POP_SIZE; i++) {
        pop[i] = alloc_chromosome();
        next_pop[i] = alloc_chromosome();
        init_chromosome_random(pop[i], &g_rng_state);
    }
    int *dup_of = malloc(sizeof(int) * POP_SIZE);
    int *to_eval = malloc(sizeof(int) * POP_SIZE);

    double best_ever = -1.0;
    int stagnant_gens = 0;
    double mut_rate = MUTATION_RATE;
    int solved = 0;
    int gens_run = 0;
    char fname[512];

    for (int gen = 0; gen < GENERATIONS && !solved; gen++) {
        double max_fit = -1.0, sum_fit = 0.0;
        int best_idx = 0;
        int skipped = 0;
        gens_run = gen + 1;

        int n_eval = 0;
        for (int i = 0; i < POP_SIZE; i++) {
            dup_of[i] = -1;
            if (pop[i]->evaluated) continue;
            pop[i]->hash = hash_chromosome(pop[i]);
            for (int j = 0; j < i; j++) {
                if (dup_of[j] < 0 && pop[j]->hash == pop[i]->hash &&
                    chromosomes_equal(pop[j], pop[i])) { dup_of[i] = j; break; }
            }
            if (dup_of[i] >= 0) skipped++;
            else to_eval[n_eval++] = i;
        }

        #pragma omp parallel for schedule(dynamic, 1)
        for (int e = 0; e < n_eval; e++) {
            evaluate_chromosome(pop[to_eval[e]], &scratch[omp_get_thread_num()]);
        }

        for (int i = 0; i < POP_SIZE; i++) {
            if (dup_of[i] >= 0) copy_chromosome_evaluated(pop[i], pop[dup_of[i]]);
        }

        for (int i = 0; i < POP_SIZE; i++) {
            if (pop[i]->fitness > max_fit) { max_fit = pop[i]->fitness; best_idx = i; }
            sum_fit += pop[i]->fitness;
        }

        if (max_fit > best_ever) {
            best_ever = max_fit;
            stagnant_gens = 0;
            mut_rate = MUTATION_RATE;
        } else {
            stagnant_gens++;
            if (stagnant_gens == STAGNATION_LIMIT) {
                mut_rate = MUTATION_RATE * HYPERMUTATION_FACTOR;
                printf("Generation %d: stagnant for %d gens, hypermutation on (rate=%.4f)\n",
                       gen, STAGNATION_LIMIT, mut_rate);
            }
        }

        printf("Generation %d: best=%.4f avg=%.4f per-size avg cover [", gen, max_fit, sum_fit / POP_SIZE);
        for (int si = 0; si < NUM_SIZES_USED; si++) {
            printf("%sN=%d:%.3f", si ? " " : "", SIZES[si], pop[best_idx]->avg_frac[si]);
        }
        printf("] skipped=%d\n", skipped);

        if (max_fit >= 1.0 - 1e-12) {
            solved = 1;
            printf("Solved at generation %d (%d generations evaluated): full tours from all starts on all training sizes!\n",
                   gen, gens_run);
            build_filename(fname, sizeof(fname), "canonical_chromosome");
            write_chromosome_to_file(fname, pop[best_idx]);
            printf("Wrote %s\n", fname);
            break;
        }

        copy_chromosome_evaluated(next_pop[0], pop[best_idx]);

        for (int i = 1; i < POP_SIZE; i++) {
            int ia = tournament_select(pop, POP_SIZE, &g_rng_state);
            int ib = tournament_select(pop, POP_SIZE, &g_rng_state);
            Chromosome *child = next_pop[i];
            crossover(pop[ia], pop[ib], child, &g_rng_state);
            mutate(child, mut_rate, &g_rng_state);
            child->evaluated = 0;
        }

        Chromosome **tmp = pop;
        pop = next_pop;
        next_pop = tmp;
    }

    if (!solved) {
        int best_idx = 0;
        double best_fit = -1.0;
        for (int i = 0; i < POP_SIZE; i++) {
            if (pop[i]->fitness > best_fit) { best_fit = pop[i]->fitness; best_idx = i; }
        }

        printf("Finished %d generations. Best fitness %.4f, per-size avg cover [",
               GENERATIONS, best_fit);
        for (int si = 0; si < NUM_SIZES_USED; si++) {
            printf("%sN=%d:%.3f", si ? " " : "", SIZES[si], pop[best_idx]->avg_frac[si]);
        }
        printf("]\n");

        build_filename(fname, sizeof(fname), "canonical_best_chromosome");
        write_chromosome_to_file(fname, pop[best_idx]);
        printf("Wrote %s\n", fname);
    }

    printf("RESULT seed=%u generations_run=%d max_generations=%d early_exit=%d\n",
           seed_used, gens_run, GENERATIONS, solved);

    for (int i = 0; i < POP_SIZE; i++) {
        free_chromosome(pop[i]);
        free_chromosome(next_pop[i]);
    }
    free(pop);
    free(next_pop);
    free(dup_of);
    free(to_eval);
    for (int t = 0; t < nthreads; t++) free_scratch(&scratch[t]);
    free(scratch);
    free_tables();
    return 0;
}
