/* sim.c - tick-based intersection simulation + both signal controllers
 *
 * 1 tick = 1 second. Phase 0 = North/South green, phase 1 = East/West green.
 * Each tick: (1) vehicles arrive, (2) signal logic runs and green lanes
 * discharge vehicles, (3) statistics are sampled.
 */
#include "traffic.h"
#include <string.h>
#include <math.h>

/* ---------- Random numbers (xorshift64*, portable & reproducible) ---------- */
static uint64_t rng_seed_mix(uint32_t seed)
{
    uint64_t z = seed + 0x9E3779B97F4A7C15ULL;       /* splitmix64 step */
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    z ^= z >> 31;
    return z ? z : 1;
}

static double rng_uniform(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x >> 12; x ^= x << 25; x ^= x >> 27;
    *s = x;
    return ((x * 2685821657736338717ULL) >> 11) * (1.0 / 9007199254740992.0);
}

/* ---------- Simulation state ---------- */
typedef struct {
    Lane     lane[NUM_DIR];
    uint64_t rng;
    int      phase;          /* 0 = NS, 1 = EW */
    int      in_yellow;
    int      yellow_left;
    int      green_elapsed;
    int      green_target;
    int      empty_streak;
    long     green_ticks, wasted_ticks;
    long     q_sum[NUM_DIR];
    int      q_max[NUM_DIR];
} Sim;

static Sim sim;              /* ~64 KB, kept static to stay off the stack */

void config_default(Config *c)
{
    c->sim_seconds  = 3600;
    c->arrival_prob[NORTH] = c->arrival_prob[SOUTH] = 0.10;
    c->arrival_prob[EAST]  = c->arrival_prob[WEST]  = 0.20;
    c->fixed_green  = 30;
    c->min_green    = 10;
    c->max_green    = 50;
    c->green_budget = 60;    /* same total green as fixed mode: 2 x 30 s */
    c->yellow       = 3;
    c->startup_lost = 2;
    c->headway      = 2;
    c->gap_ticks    = 3;
    c->demo_ticks   = 0;
}

/* ---------- Optimization logic ---------- */

/* Demand of a phase = longest of its two lanes (they discharge in parallel). */
static int phase_demand(const Sim *s, int phase)
{
    int a = lane_size(&s->lane[phase * 2]);
    int b = lane_size(&s->lane[phase * 2 + 1]);
    return a > b ? a : b;
}

/* Density-proportional green time:
 *   density = demand(phase) / (demand(NS) + demand(EW))
 *   green   = min_green + density * (budget - 2*min_green), clamped to [min,max]
 */
static int optimized_green(const Sim *s, const Config *c, int phase)
{
    int d0 = phase_demand(s, 0), d1 = phase_demand(s, 1);
    int total = d0 + d1;
    double density = total ? (double)(phase ? d1 : d0) / total : 0.5;
    int g = c->min_green +
            (int)lround(density * (c->green_budget - 2 * c->min_green));
    if (g < c->min_green) g = c->min_green;
    if (g > c->max_green) g = c->max_green;
    return g;
}

static void begin_green(Sim *s, const Config *c, Mode mode)
{
    s->in_yellow     = 0;
    s->green_elapsed = 0;
    s->empty_streak  = 0;
    s->green_target  = (mode == MODE_FIXED) ? c->fixed_green
                                            : optimized_green(s, c, s->phase);
}

/* One second of signal operation: discharge vehicles, decide when to switch. */
static void signal_step(Sim *s, const Config *c, Mode mode, int now)
{
    if (s->in_yellow) {
        if (--s->yellow_left <= 0) {
            s->phase ^= 1;
            begin_green(s, c, mode);
        }
        return;
    }

    int a = s->phase * 2, b = a + 1;           /* lanes with green */
    int o1 = (s->phase ^ 1) * 2, o2 = o1 + 1;  /* lanes with red   */

    s->green_elapsed++;
    s->green_ticks++;

    int empty = (lane_size(&s->lane[a]) == 0 && lane_size(&s->lane[b]) == 0);
    if (empty) { s->wasted_ticks++; s->empty_streak++; }
    else       { s->empty_streak = 0; }

    /* Discharge: nothing moves during start-up lost time, then 1 car per headway */
    if (s->green_elapsed > c->startup_lost &&
        (s->green_elapsed - c->startup_lost - 1) % c->headway == 0) {
        lane_dequeue(&s->lane[a], now);
        lane_dequeue(&s->lane[b], now);
    }

    int other_waiting = lane_size(&s->lane[o1]) + lane_size(&s->lane[o2]) > 0;
    int end = (s->green_elapsed >= s->green_target);

    /* Gap-out: stop wasting green on an empty approach if someone is waiting */
    if (mode == MODE_OPTIMIZED && !end &&
        s->green_elapsed >= c->min_green &&
        s->empty_streak >= c->gap_ticks && other_waiting)
        end = 1;

    if (end) { s->in_yellow = 1; s->yellow_left = c->yellow; }
}

/* ---------- Live console view ---------- */
static void demo_print(const Sim *s, int now)
{
    printf("t=%4d | %s %-6s", now, s->phase ? "E-W" : "N-S",
           s->in_yellow ? "YELLOW" : "GREEN");
    printf(" (%2d/%2ds) |", s->green_elapsed, s->green_target);
    for (int d = 0; d < NUM_DIR; d++)
        printf(" %c:%-3d", DIR_NAME[d][0], lane_size(&s->lane[d]));
    printf("\n");
}

/* ---------- Main entry: run one simulation ---------- */
void run_simulation(const Config *cfg, Mode mode, uint32_t seed, Metrics *m)
{
    memset(&sim, 0, sizeof sim);
    for (int d = 0; d < NUM_DIR; d++) lane_init(&sim.lane[d]);
    sim.rng   = rng_seed_mix(seed);
    sim.phase = 0;
    begin_green(&sim, cfg, mode);

    long arrived = 0;
    for (int t = 0; t < cfg->sim_seconds; t++) {
        /* 1. arrivals - always 4 random draws per tick so both modes see
              the identical arrival sequence for a given seed (paired test) */
        for (int d = 0; d < NUM_DIR; d++) {
            if (rng_uniform(&sim.rng) < cfg->arrival_prob[d]) {
                if (lane_enqueue(&sim.lane[d], t)) arrived++;
                else sim.lane[d].dropped++;
            }
        }
        /* 2. signal + discharge */
        signal_step(&sim, cfg, mode, t);

        /* 3. sample queue lengths */
        for (int d = 0; d < NUM_DIR; d++) {
            int q = lane_size(&sim.lane[d]);
            sim.q_sum[d] += q;
            if (q > sim.q_max[d]) sim.q_max[d] = q;
        }
        if (t < cfg->demo_ticks) demo_print(&sim, t);
    }

    /* ---- Collect metrics. Vehicles still queued at the end are counted
          with the time they have waited so far, so an overloaded signal
          cannot look good by simply never serving anyone. ---- */
    long   n = 0, sum = 0, served = 0, remaining = 0, dropped = 0;
    double sumsq = 0;
    int    maxw = 0;
    for (int d = 0; d < NUM_DIR; d++) {
        Lane *l = &sim.lane[d];
        n += l->served; sum += l->total_wait; sumsq += l->sum_sq_wait;
        served += l->served; dropped += l->dropped;
        if (l->max_wait > maxw) maxw = l->max_wait;
        for (int i = 0; i < l->size; i++) {
            int w = cfg->sim_seconds - lane_arrival_at(l, i);
            n++; sum += w; sumsq += (double)w * w;
            if (w > maxw) maxw = w;
        }
        remaining += l->size;
    }
    memset(m, 0, sizeof *m);
    m->arrived   = arrived;
    m->served    = served;
    m->remaining = remaining;
    m->dropped   = dropped;
    if (n > 0) {
        m->avg_wait = (double)sum / n;
        double var  = sumsq / n - m->avg_wait * m->avg_wait;
        m->std_wait = var > 0 ? sqrt(var) : 0.0;
    }
    m->max_wait          = maxw;
    m->throughput_per_hr = served * 3600.0 / cfg->sim_seconds;
    for (int d = 0; d < NUM_DIR; d++) {
        m->avg_queue[d] = (double)sim.q_sum[d] / cfg->sim_seconds;
        m->max_queue[d] = sim.q_max[d];
    }
    m->wasted_green_pct = sim.green_ticks
        ? 100.0 * sim.wasted_ticks / sim.green_ticks : 0.0;
}
