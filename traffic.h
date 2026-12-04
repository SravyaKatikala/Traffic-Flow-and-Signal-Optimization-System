/* traffic.h - shared types and prototypes for the traffic signal simulator */
#ifndef TRAFFIC_H
#define TRAFFIC_H

#include <stdint.h>
#include <stdio.h>

#define NUM_DIR 4
#define MAX_Q   4096          /* capacity of each lane queue */

/* Order matters: lanes 0,1 form phase 0 (North-South), lanes 2,3 phase 1 (East-West) */
enum Direction { NORTH = 0, SOUTH = 1, EAST = 2, WEST = 3 };
typedef enum { MODE_FIXED = 0, MODE_OPTIMIZED = 1 } Mode;

extern const char *DIR_NAME[NUM_DIR];

/* ---------- Queue (one per lane) ---------- */
typedef struct {
    int arrival_time[MAX_Q];  /* circular buffer of arrival ticks */
    int front, size;
    long   served;            /* vehicles that left the lane */
    long   dropped;           /* arrivals lost because queue was full */
    long   total_wait;        /* sum of waiting time of departed vehicles */
    double sum_sq_wait;       /* sum of squares (for std deviation) */
    int    max_wait;
} Lane;

void lane_init(Lane *l);
int  lane_enqueue(Lane *l, int now);               /* 1 = ok, 0 = full   */
int  lane_dequeue(Lane *l, int now);               /* returns wait, -1 if empty */
int  lane_size(const Lane *l);
int  lane_arrival_at(const Lane *l, int index);    /* index 0 = front     */

/* ---------- Configuration ---------- */
typedef struct {
    int    sim_seconds;       /* length of one run (1 tick = 1 second)      */
    double arrival_prob[NUM_DIR]; /* P(vehicle arrives) per second per lane  */
    int    fixed_green;       /* green time per phase in fixed mode          */
    int    min_green;         /* optimized: lower bound on green             */
    int    max_green;         /* optimized: upper bound on green (anti-starvation) */
    int    green_budget;      /* optimized: total green shared by 2 phases   */
    int    yellow;            /* clearance time between phases               */
    int    startup_lost;      /* seconds at start of green before 1st car moves */
    int    headway;           /* seconds between cars once flowing (2 s ~ 1800 veh/h) */
    int    gap_ticks;         /* optimized: empty seconds before gap-out     */
    int    demo_ticks;        /* >0: print a live view for this many ticks   */
} Config;

void config_default(Config *c);

/* ---------- Results ---------- */
typedef struct {
    long   arrived, served, remaining, dropped;
    double avg_wait, std_wait, max_wait;     /* seconds, all vehicles that arrived */
    double throughput_per_hr;
    double avg_queue[NUM_DIR];
    int    max_queue[NUM_DIR];
    double wasted_green_pct;                 /* green seconds with no vehicle waiting */
} Metrics;

void run_simulation(const Config *cfg, Mode mode, uint32_t seed, Metrics *out);

/* ---------- Statistics helpers ---------- */
double stat_mean(const double *x, int n);
double stat_stddev(const double *x, int n);      /* sample std deviation */

#endif
