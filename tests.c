/* tests.c - basic correctness checks (run with: make test) */
#include "traffic.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static Lane L;

static void test_queue(void)
{
    lane_init(&L);
    assert(lane_dequeue(&L, 5) == -1);               /* empty queue */
    lane_enqueue(&L, 2); lane_enqueue(&L, 4); lane_enqueue(&L, 7);
    assert(lane_size(&L) == 3);
    assert(lane_dequeue(&L, 10) == 8);               /* FIFO: arrived at 2 */
    assert(lane_dequeue(&L, 10) == 6);
    assert(lane_size(&L) == 1 && L.served == 2 && L.max_wait == 8);
    for (int i = 0; i < MAX_Q - 1; i++) assert(lane_enqueue(&L, i));
    assert(lane_enqueue(&L, 0) == 0);                /* full */
    printf("PASS queue\n");
}

static void test_conservation(void)
{
    Config c; config_default(&c);
    for (int mode = 0; mode < 2; mode++) {
        Metrics m;
        run_simulation(&c, (Mode)mode, 42, &m);
        assert(m.arrived == m.served + m.remaining);  /* no vehicle lost */
        assert(m.avg_wait >= 0 && m.max_wait >= m.avg_wait);
        assert(m.wasted_green_pct >= 0 && m.wasted_green_pct <= 100);
    }
    printf("PASS conservation\n");
}

static void test_reproducible(void)
{
    Config c; config_default(&c);
    Metrics a, b;
    run_simulation(&c, MODE_OPTIMIZED, 7, &a);
    run_simulation(&c, MODE_OPTIMIZED, 7, &b);
    assert(a.served == b.served && a.avg_wait == b.avg_wait);
    printf("PASS reproducible\n");
}

static void test_same_arrivals(void)
{
    Config c; config_default(&c);
    Metrics f, o;
    run_simulation(&c, MODE_FIXED, 99, &f);
    run_simulation(&c, MODE_OPTIMIZED, 99, &o);
    assert(f.arrived == o.arrived);                   /* paired comparison valid */
    printf("PASS same arrivals in both modes\n");
}

static void test_no_traffic(void)
{
    Config c; config_default(&c);
    for (int d = 0; d < NUM_DIR; d++) c.arrival_prob[d] = 0.0;
    Metrics m;
    run_simulation(&c, MODE_OPTIMIZED, 1, &m);
    assert(m.arrived == 0 && m.avg_wait == 0.0);
    printf("PASS empty road\n");
}

static void test_optimized_helps(void)
{
    Config c; config_default(&c);
    c.arrival_prob[0] = c.arrival_prob[1] = 0.05;     /* light NS, heavy EW */
    c.arrival_prob[2] = c.arrival_prob[3] = 0.22;
    double f = 0, o = 0;
    for (int s = 0; s < 20; s++) {
        Metrics a, b;
        run_simulation(&c, MODE_FIXED, 500 + s, &a);
        run_simulation(&c, MODE_OPTIMIZED, 500 + s, &b);
        f += a.avg_wait; o += b.avg_wait;
    }
    assert(o < f);
    printf("PASS optimized beats fixed on uneven traffic (%.1f s vs %.1f s)\n", o / 20, f / 20);
}

int main(void)
{
    test_queue();
    test_conservation();
    test_reproducible();
    test_same_arrivals();
    test_no_traffic();
    test_optimized_helps();
    printf("All tests passed.\n");
    return 0;
}
