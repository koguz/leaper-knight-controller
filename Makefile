CC := clang
OMP_PREFIX := $(shell brew --prefix libomp 2>/dev/null)
CFLAGS := -O3 -Wall -Wextra -std=c11
LDFLAGS :=
ifneq ($(OMP_PREFIX),)
# macOS: Apple clang + Homebrew libomp
OMP_CFLAGS := -Xpreprocessor -fopenmp -I$(OMP_PREFIX)/include
OMP_LDFLAGS := -L$(OMP_PREFIX)/lib -lomp
else
# Linux / WSL / MSYS2: gcc has OpenMP built in
CC := gcc
OMP_CFLAGS := -fopenmp
OMP_LDFLAGS := -fopenmp
endif

TARGETS := rawmask_ga rawmask_replay rawmask_peel rawmask_warnsdorff_agree \
           canonical_ga canonical_replay \
           warnsdorff warnsdorff_open warnsdorff_open_base warnsdorff_open_low

.PHONY: all clean

all: $(TARGETS)

# Move-mask GA (main experiments, alpha sweep, single-size training)
rawmask_ga: rawmask_ga.c rawmask_common.h
	$(CC) $(CFLAGS) $(OMP_CFLAGS) -o $@ $< $(LDFLAGS) $(OMP_LDFLAGS) -lm

rawmask_replay: rawmask_replay.c rawmask_common.h
	$(CC) $(CFLAGS) -o $@ $<

rawmask_peel: rawmask_peel.c rawmask_common.h
	$(CC) $(CFLAGS) $(OMP_CFLAGS) -o $@ $< $(LDFLAGS) $(OMP_LDFLAGS)

rawmask_warnsdorff_agree: rawmask_warnsdorff_agree.c rawmask_common.h
	$(CC) $(CFLAGS) -o $@ $<

# Symmetry-reduced GA
canonical_ga: canonical_ga.c canonical_common.h knight_mask_lookup.h compound_leaper_mask_lookup.h
	$(CC) $(CFLAGS) $(OMP_CFLAGS) -o $@ $< $(LDFLAGS) $(OMP_LDFLAGS) -lm

canonical_replay: canonical_replay.c canonical_common.h knight_mask_lookup.h compound_leaper_mask_lookup.h
	$(CC) $(CFLAGS) -o $@ $<

# Warnsdorff's rule: closed tours (H), open tours and the base/low ablations
warnsdorff: warnsdorff.c
	$(CC) $(CFLAGS) -o $@ $<

warnsdorff_open: warnsdorff_open.c
	$(CC) $(CFLAGS) -o $@ $<

warnsdorff_open_base: warnsdorff_open_base.c
	$(CC) $(CFLAGS) -o $@ $<

warnsdorff_open_low: warnsdorff_open_low.c
	$(CC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(TARGETS) *.o
