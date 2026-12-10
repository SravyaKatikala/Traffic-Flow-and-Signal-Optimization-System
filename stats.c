/* stats.c - small statistics helpers */
#include "traffic.h"
#include <math.h>

double stat_mean(const double *x, int n)
{
    double s = 0;
    for (int i = 0; i < n; i++) s += x[i];
    return n ? s / n : 0.0;
}

double stat_stddev(const double *x, int n)
{
    if (n < 2) return 0.0;
    double m = stat_mean(x, n), s = 0;
    for (int i = 0; i < n; i++) s += (x[i] - m) * (x[i] - m);
    return sqrt(s / (n - 1));
}
