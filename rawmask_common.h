// this is the move mask - the main experiment of the paper.
// it is called rawmask because it was an ablation, and
// it is kept as is in the source code.

#ifndef RAWMASK_COMMON_H
#define RAWMASK_COMMON_H

#include <string.h>

#define NUM_MOVES 8
#define NUM_MASKS 256

/* knight: (dc,dr) = (1,2)(2,1)(2,-1)(1,-2)(-1,-2)(-2,-1)(-2,1)(-1,2) */
static const int KNIGHT_DR[NUM_MOVES] = { 2, 1, -1, -2, -2, -1,  1,  2 };
static const int KNIGHT_DC[NUM_MOVES] = { 1, 2,  2,  1, -1, -2, -2, -1 };

/* compound leaper: (dc,dr) = (0,3)(2,2)(3,0)(2,-2)(0,-3)(-2,-2)(-3,0)(-2,2) */
static const int LEAPER_DR[NUM_MOVES] = { 3, 2, 0, -2, -3, -2,  0,  2 };
static const int LEAPER_DC[NUM_MOVES] = { 0, 2, 3,  2,  0, -2, -3, -2 };

static int MOVE_DR[NUM_MOVES], MOVE_DC[NUM_MOVES];
static const char *PIECE = "leaper";

static int set_piece(const char *name) {
    if (strcmp(name, "knight") == 0) {
        memcpy(MOVE_DR, KNIGHT_DR, sizeof(KNIGHT_DR));
        memcpy(MOVE_DC, KNIGHT_DC, sizeof(KNIGHT_DC));
        PIECE = "knight";
    } else if (strcmp(name, "leaper") == 0) {
        memcpy(MOVE_DR, LEAPER_DR, sizeof(LEAPER_DR));
        memcpy(MOVE_DC, LEAPER_DC, sizeof(LEAPER_DC));
        PIECE = "leaper";
    } else {
        return -1;
    }
    return 0;
}

static inline int nth_move(unsigned int mask, int rank) {
    while (rank-- > 0) mask &= mask - 1;
    return __builtin_ctz(mask);
}

#endif
