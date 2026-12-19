#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdbool.h>

#define VARIANT "original"

static int leaper_cx[] = { 2,  2, -2, -2,  3,  0, -3,  0};
static int leaper_cy[] = {-2,  2,  2, -2,  0, -3,  0,  3};
/* Move pattern for the knight (1, 2) */
static int knight_cx[] = { 2,  1, -1, -2, -2, -1,  1,  2};
static int knight_cy[] = { 1,  2,  2,  1, -1, -2, -2, -1};

static int *cx = leaper_cx;
static int *cy = leaper_cy;
static const char *piece = "leaper";

#define MOVE_COUNT (int)(sizeof(leaper_cx) / sizeof(leaper_cx[0]))

static bool setPiece(const char *name)
{
    if (strcmp(name, "leaper") == 0) { cx = leaper_cx; cy = leaper_cy; piece = "leaper"; return true; }
    if (strcmp(name, "knight") == 0) { cx = knight_cx; cy = knight_cy; piece = "knight"; return true; }
    return false;
}


bool limits(int x, int y, int n)
{
    return ((x >= 0 && y >= 0) && (x < n && y < n));
}

bool isempty(int a[], int x, int y, int n)
{
    return (limits(x, y, n)) && (a[y*n+x] < 0);
}

int getDegree(int a[], int x, int y, int n)
{
    int count = 0;
    for (int i = 0; i < MOVE_COUNT; ++i)
        if (isempty(a, (x + cx[i]), (y + cy[i]), n))
            count++;

    return count;
}

bool nextMove(int a[], int *x, int *y, int n)
{
    int min_deg_idx = -1, c, min_deg = (MOVE_COUNT+1), nx, ny;

    int start = rand()%MOVE_COUNT;
    for (int count = 0; count < MOVE_COUNT; ++count)
    {
        int i = (start + count)%MOVE_COUNT;
        nx = *x + cx[i];
        ny = *y + cy[i];
        if ((isempty(a, nx, ny, n)) &&
           (c = getDegree(a, nx, ny, n)) < min_deg)
        {
            min_deg_idx = i;
            min_deg = c;
        }
    }

    if (min_deg_idx == -1)
        return false;

    nx = *x + cx[min_deg_idx];
    ny = *y + cy[min_deg_idx];

    a[ny*n + nx] = a[(*y)*n + (*x)]+1;

    *x = nx;
    *y = ny;

    return true;
}

void print(int a[], int n)
{
    for (int i = 0; i < n; ++i)
    {
        for (int j = 0; j < n; ++j)
            printf("%d\t",a[j*n+i]);
        printf("\n");
    }
}

int runAttempt(int a[], int n, int sx, int sy)
{
    for (int i = 0; i < n*n; ++i)
        a[i] = -1;

    int x = sx, y = sy;
    a[y*n+x] = 1; /* Mark first move. */

    int visited = 1;
    while (visited < n*n && nextMove(a, &x, &y, n))
        visited++;

    return visited;
}


bool findOpenTour(int n)
{
    int *a = malloc(n*n*sizeof(int));

    /* Random initial position */
    int sx = rand()%n;
    int sy = rand()%n;

    bool ok = (runAttempt(a, n, sx, sy) == n*n);

    if (ok)
        print(a, n);

    free(a);
    return ok;
}

void runStats(int n, unsigned long seed)
{
    int *a = malloc(n*n*sizeof(int));
    long completed = 0;
    int best = 0;
    double sum_cov = 0.0;

    for (int sy = 0; sy < n; ++sy)
        for (int sx = 0; sx < n; ++sx)
        {
            unsigned long h = seed * 1000003UL + (unsigned long)n;
            h = h * 1000003UL + (unsigned long)(sy*n + sx);
            h ^= h >> 31; h *= 0x9E3779B97F4A7C15UL; h ^= h >> 29;
            srand((unsigned)h);

            int v = runAttempt(a, n, sx, sy);
            if (v == n*n) completed++;
            if (v > best) best = v;
            sum_cov += (double)v / (n*n);
        }

    long attempts = (long)n*n;
    printf("%s,%s,%d,%ld,%ld,%.6f,%.6f,%.6f\n", piece, VARIANT, n, attempts,
           completed, (double)completed / attempts, sum_cov / attempts,
           (double)best / (n*n));
    free(a);
}

static int usage(const char *prog)
{
    fprintf(stderr, "Usage: %s [N] [leaper|knight]\n"
                    "       %s --stats N [leaper|knight] [seed]\n", prog, prog);
    return 1;
}

/* Driver code */
int main(int argc, char *argv[])
{
    if (argc > 1 && strcmp(argv[1], "--stats") == 0)
    {
        if (argc < 3) return usage(argv[0]);
        int n = atoi(argv[2]);
        if (n <= 0) return usage(argv[0]);
        if (argc > 3 && !setPiece(argv[3])) return usage(argv[0]);
        unsigned long seed = (argc > 4) ? strtoul(argv[4], NULL, 10) : 1UL;
        runStats(n, seed);
        return 0;
    }

    int n = 8;

    if (argc > 1)
    {
        n = atoi(argv[1]);
        if (n <= 0) return usage(argv[0]);
    }
    if (argc > 2 && !setPiece(argv[2])) return usage(argv[0]);

    srand(time(NULL));

    while (!findOpenTour(n)) { ; }

    return 0;
}
