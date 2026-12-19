/* C program to for Knight's tour problem using
   Warnsdorff's algorithm */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <stdbool.h>

static int cx[] = { 2,  2, -2, -2,  3,  0, -3,  0};
static int cy[] = {-2,  2,  2, -2,  0, -3,  0,  3};

#define MOVE_COUNT (int)(sizeof(cx) / sizeof(cx[0]))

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

bool neighbour(int x, int y, int xx, int yy)
{
    for (int i = 0; i < MOVE_COUNT; ++i)
        if (((x+cx[i]) == xx)&&((y + cy[i]) == yy))
            return true;

    return false;
}

bool findClosedTour(int n)
{
    int *a = malloc(n*n*sizeof(int));
    for (int i = 0; i < n*n; ++i)
        a[i] = -1;

    int sx = rand()%n;
    int sy = rand()%n;

    int x = sx, y = sy;
    a[y*n+x] = 1;

    bool ok = true;
    for (int i = 0; i < n*n-1; ++i)
        if (nextMove(a, &x, &y, n) == 0)
        {
            ok = false;
            break;
        }

    if (ok && !neighbour(x, y, sx, sy))
        ok = false;

    if (ok)
        print(a, n);

    free(a);
    return ok;
}

int main(int argc, char *argv[])
{
    int n = 8;

    if (argc > 1)
    {
        n = atoi(argv[1]);
        if (n <= 0)
        {
            fprintf(stderr, "Usage: %s [N]\n", argv[0]);
            return 1;
        }
    }

    srand(time(NULL));

    while (!findClosedTour(n)) { ; }

    return 0;
}
