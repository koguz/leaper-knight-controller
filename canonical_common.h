// Even though this is called canonical, it's the initial version.
// The new one, without reductions, produce much better results...

#ifndef CANONICAL_COMMON_H
#define CANONICAL_COMMON_H

#include <stdint.h>
#include <string.h>

#include "knight_mask_lookup.h"
#include "compound_leaper_mask_lookup.h"

#define NUM_MOVES 8
#define KNIGHT_CLASSES 43
#define LEAPER_CLASSES 51
#define MAX_CLASSES 51

static const int KNIGHT_DR[NUM_MOVES] = { 2, 1, -1, -2, -2, -1,  1,  2 };
static const int KNIGHT_DC[NUM_MOVES] = { 1, 2,  2,  1, -1, -2, -2, -1 };

static const int LEAPER_DR[NUM_MOVES] = { 3, 2, 0, -2, -3, -2,  0,  2 };
static const int LEAPER_DC[NUM_MOVES] = { 0, 2, 3,  2,  0, -2, -3, -2 };

static int MOVE_DR[NUM_MOVES], MOVE_DC[NUM_MOVES];
static uint8_t LK_CLASS[256], LK_CANON[256], LK_TRANS[256];
static uint8_t FWD_INDEX[8][8];
static uint8_t INV_INDEX[8][8];
static int NUM_CLASSES;
static int CLASS_K[MAX_CLASSES];
static const char *PIECE = "leaper"; // default

static int set_piece(const char *name) {
    if (strcmp(name, "knight") == 0) {
        memcpy(MOVE_DR, KNIGHT_DR, sizeof(KNIGHT_DR));
        memcpy(MOVE_DC, KNIGHT_DC, sizeof(KNIGHT_DC));
        for (int m = 0; m < 256; m++) {
            LK_CLASS[m] = KNIGHT_MASK_LOOKUP[m].class_id;
            LK_CANON[m] = KNIGHT_MASK_LOOKUP[m].canonical_mask;
            LK_TRANS[m] = KNIGHT_MASK_LOOKUP[m].transformation_id;
        }
        memcpy(FWD_INDEX, KNIGHT_TRANSFORM_INDEX, sizeof(FWD_INDEX));
        memcpy(INV_INDEX, KNIGHT_INVERSE_INDEX, sizeof(INV_INDEX));
        NUM_CLASSES = KNIGHT_CLASSES;
        PIECE = "knight";
    } else if (strcmp(name, "leaper") == 0) {
        memcpy(MOVE_DR, LEAPER_DR, sizeof(LEAPER_DR));
        memcpy(MOVE_DC, LEAPER_DC, sizeof(LEAPER_DC));
        for (int m = 0; m < 256; m++) {
            LK_CLASS[m] = COMPOUND_LEAPER_MASK_LOOKUP[m].class_id;
            LK_CANON[m] = COMPOUND_LEAPER_MASK_LOOKUP[m].canonical_mask;
            LK_TRANS[m] = COMPOUND_LEAPER_MASK_LOOKUP[m].transformation_id;
        }
        memcpy(FWD_INDEX, COMPOUND_LEAPER_TRANSFORM_INDEX, sizeof(FWD_INDEX));
        memcpy(INV_INDEX, COMPOUND_LEAPER_INVERSE_INDEX, sizeof(INV_INDEX));
        NUM_CLASSES = LEAPER_CLASSES;
        PIECE = "leaper";
    } else {
        return -1;
    }
    for (int m = 0; m < 256; m++) {
        CLASS_K[LK_CLASS[m]] = __builtin_popcount((unsigned int)m);
    }
    return 0;
}

static inline unsigned int apply_transform_mask(unsigned int mask, int t) {
    unsigned int out = 0;
    for (int m = 0; m < NUM_MOVES; m++) {
        if (mask & (1u << m)) out |= 1u << FWD_INDEX[t][m];
    }
    return out;
}

static inline void apply_transform_pos(int N, int row, int col, int t,
                                       int *out_row, int *out_col) {
    int x = 2 * col - (N - 1);
    int y = 2 * row - (N - 1);
    int tx, ty;
    switch (t) {
        default:
        case 0: tx =  x; ty =  y; break; // identity
        case 1: tx =  y; ty = -x; break; // 90
        case 2: tx = -x; ty = -y; break; // 180
        case 3: tx = -y; ty =  x; break; // 270
        case 4: tx =  y; ty =  x; break; // diag
        case 5: tx =  x; ty = -y; break; // x
        case 6: tx = -y; ty = -x; break; // diag
        case 7: tx = -x; ty =  y; break; // y
    }
    *out_col = (tx + (N - 1)) / 2;
    *out_row = (ty + (N - 1)) / 2;
}

static inline int select_frame(int N, int row, int col) {
    int best_t = 0;
    int best_key = 0;
    for (int t = 0; t < 8; t++) {
        int tr, tc;
        apply_transform_pos(N, row, col, t, &tr, &tc);
        int key = tr * N + tc;
        if (t == 0 || key < best_key) { best_key = key; best_t = t; }
    }
    return best_t;
}

static inline int decode_action(unsigned int mask, int rank, int t) {
    unsigned int mask_t = apply_transform_mask(mask, t);
    uint8_t canon = LK_CANON[mask_t];
    int t2 = LK_TRANS[mask_t];
    int seen = -1;
    for (int m = 0; m < NUM_MOVES; m++) {
        if (canon & (1u << m)) {
            if (++seen == rank) {
                return INV_INDEX[t][INV_INDEX[t2][m]];
            }
        }
    }
    return -1;
}

#endif
