/* main.c - runs fixed vs optimized signals over many seeds and compares them
 *
 * Usage:
 *   ./traffic                         run every built-in scenario, 30 runs each
 *   ./traffic -s heavy_ew -r 50       one scenario, 50 random seeds
 *   ./traffic -p 0.1 0.1 0.3 0.3      custom arrival probabilities N S E W
 *   ./traffic -d 120                  live console demo of first 120 s (optimized)
 *   ./traffic -t 7200 -o out/         2-hour runs, write CSV files into out/
 */
#include "traffic.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

typedef struct { const char *name, *desc; double p[NUM_DIR]; } Scenario;

static const Scenario SCENARIOS[] = {
    { "balanced",   "Equal traffic on all approaches",      {0.12, 0.12, 0.12, 0.12} },
    { "heavy_ew",   "East-West much busier than North-South",{0.05, 0.05, 0.22, 0.22} },
    { "rush_hour",  "Everything busy, uneven",              {0.18, 0.14, 0.20, 0.16} },
    { "one_way",    "One approach (East) dominates",        {0.04, 0.04, 0.25, 0.05} },
    { "light",      "Quiet road, very little traffic",      {0.03, 0.03, 0.04, 0.04} },
};
#define N_SCEN ((int)(sizeof SCENARIOS / sizeof SCENARIOS[0]))
#define MAX_RUNS 1000

static double improvement(double before, double after)   /* % reduction */
{
    return before > 1e-9 ? 100.0 * (before - after) / before : 0.0;
}

static void usage(const char *prog)
{
    printf("Usage: %s [-s scenario|all] [-r runs] [-t seconds] [-p N S E W]\n"
           "          [-d demo_seconds] [-o output_dir] [-h]\n\nScenarios:\n", prog);
    for (int i = 0; i < N_SCEN; i++)
        printf("  %-10s %s  (N=%.2f S=%.2f E=%.2f W=%.2f)\n", SCENARIOS[i].name,
               SCENARIOS[i].desc, SCENARIOS[i].p[0], SCENARIOS[i].p[1],
               SCENARIOS[i].p[2], SCENARIOS[i].p[3]);
}

static void row(const char *label, double f, double o, int lower_is_better, FILE *csv,
                const char *scen)
{
    double imp = lower_is_better ? improvement(f, o) : -improvement(f, o);
    printf("  %-26s %10.2f %10.2f %9.1f%%\n", label, f, o, imp);
    if (csv) fprintf(csv, "%s,%s,%.4f,%.4f,%.2f\n", scen, label, f, o, imp);
}

/* Run both modes for one scenario and print a comparison */
static void run_scenario(const char *name, const Config *cfg, int runs,
                         FILE *runs_csv, FILE *sum_csv)
{
    static double v[2][12][MAX_RUNS];  /* [mode][metric][run] */
    enum { AVG, MAX, STD, QSUM, THR, WASTE, LEFT, SERVED, QN, QS, QE, QW };
    double diff[MAX_RUNS];

    for (int r = 0; r < runs; r++) {
        uint32_t seed = 1000u + (uint32_t)r;
        for (int mode = 0; mode < 2; mode++) {
            Metrics m;
            run_simulation(cfg, (Mode)mode, seed, &m);
            v[mode][AVG][r]    = m.avg_wait;
            v[mode][MAX][r]    = m.max_wait;
            v[mode][STD][r]    = m.std_wait;
            v[mode][QSUM][r]   = m.avg_queue[0] + m.avg_queue[1] + m.avg_queue[2] + m.avg_queue[3];
            v[mode][THR][r]    = m.throughput_per_hr;
            v[mode][WASTE][r]  = m.wasted_green_pct;
            v[mode][LEFT][r]   = (double)m.remaining;
            v[mode][SERVED][r] = (double)m.served;
            for (int d = 0; d < NUM_DIR; d++) v[mode][QN + d][r] = m.avg_queue[d];
            if (runs_csv)
                fprintf(runs_csv, "%s,%u,%s,%ld,%ld,%ld,%.3f,%.0f,%.3f,%.1f,%.3f,%.2f\n",
                        name, seed, mode ? "optimized" : "fixed", m.arrived, m.served,
                        m.remaining, m.avg_wait, (double)m.max_wait, m.std_wait,
                        m.throughput_per_hr, v[mode][QSUM][r], m.wasted_green_pct);
        }
        diff[r] = v[0][AVG][r] - v[1][AVG][r];      /* paired difference */
    }

    double mean[2][12];
    for (int mo = 0; mo < 2; mo++)
        for (int k = 0; k < 12; k++) mean[mo][k] = stat_mean(v[mo][k], runs);

    printf("\n=== Scenario: %s  (N=%.2f S=%.2f E=%.2f W=%.2f, %d runs x %d s) ===\n",
           name, cfg->arrival_prob[0], cfg->arrival_prob[1], cfg->arrival_prob[2],
           cfg->arrival_prob[3], runs, cfg->sim_seconds);
    printf("  %-26s %10s %10s %10s\n", "Metric", "Fixed", "Optimized", "Improve");
    printf("  ------------------------------------------------------------\n");
    row("Avg wait per vehicle (s)", mean[0][AVG],   mean[1][AVG],   1, sum_csv, name);
    row("Max wait (s)",             mean[0][MAX],   mean[1][MAX],   1, sum_csv, name);
    row("Std dev of wait (s)",      mean[0][STD],   mean[1][STD],   1, sum_csv, name);
    row("Avg vehicles queued",      mean[0][QSUM],  mean[1][QSUM],  1, sum_csv, name);
    row("Throughput (veh/hour)",    mean[0][THR],   mean[1][THR],   0, sum_csv, name);
    row("Wasted green (%)",         mean[0][WASTE], mean[1][WASTE], 1, sum_csv, name);
    row("Vehicles unserved at end", mean[0][LEFT],  mean[1][LEFT],  1, sum_csv, name);

    printf("  Avg queue per direction  (Fixed -> Optimized):\n   ");
    for (int d = 0; d < NUM_DIR; d++)
        printf(" %s %.1f->%.1f ", DIR_NAME[d], mean[0][QN + d], mean[1][QN + d]);
    printf("\n");

    /* paired comparison: same arrivals for both modes, so look at the difference */
    double md = stat_mean(diff, runs), sd = stat_stddev(diff, runs);
    double ci = runs > 1 ? 1.96 * sd / sqrt((double)runs) : 0.0;
    int wins = 0;
    for (int r = 0; r < runs; r++) if (diff[r] > 0) wins++;
    printf("  Paired avg-wait reduction: %.2f s  (95%% CI %.2f to %.2f); "
           "optimized better in %d/%d runs\n", md, md - ci, md + ci, wins, runs);
}

int main(int argc, char **argv)
{
    Config cfg;
    config_default(&cfg);
    const char *scen = "all", *outdir = NULL;
    int runs = 30, custom = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-s") && i + 1 < argc)      scen = argv[++i];
        else if (!strcmp(argv[i], "-r") && i + 1 < argc) runs = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-t") && i + 1 < argc) cfg.sim_seconds = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-d") && i + 1 < argc) cfg.demo_ticks = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) outdir = argv[++i];
        else if (!strcmp(argv[i], "-p") && i + 4 < argc) {
            for (int d = 0; d < NUM_DIR; d++) cfg.arrival_prob[d] = atof(argv[++i]);
            custom = 1;
        } else { usage(argv[0]); return strcmp(argv[i], "-h") ? 1 : 0; }
    }
    if (runs < 1 || runs > MAX_RUNS || cfg.sim_seconds < 1) {
        fprintf(stderr, "runs must be 1..%d and seconds >= 1\n", MAX_RUNS);
        return 1;
    }
    for (int d = 0; d < NUM_DIR; d++)
        if (cfg.arrival_prob[d] < 0 || cfg.arrival_prob[d] > 1) {
            fprintf(stderr, "arrival probabilities must be in [0,1]\n");
            return 1;
        }

    /* Live demo: show the optimized controller and exit */
    if (cfg.demo_ticks > 0) {
        Metrics m;
        if (!custom && strcmp(scen, "all"))
            for (int i = 0; i < N_SCEN; i++)
                if (!strcmp(scen, SCENARIOS[i].name))
                    memcpy(cfg.arrival_prob, SCENARIOS[i].p, sizeof cfg.arrival_prob);
        printf("Live demo (optimized signal). Letters = queue length per direction.\n");
        run_simulation(&cfg, MODE_OPTIMIZED, 1000, &m);
        return 0;
    }

    FILE *runs_csv = NULL, *sum_csv = NULL;
    if (outdir) {
        char path[512];
        snprintf(path, sizeof path, "%s/runs.csv", outdir);
        runs_csv = fopen(path, "w");
        snprintf(path, sizeof path, "%s/summary.csv", outdir);
        sum_csv = fopen(path, "w");
        if (!runs_csv || !sum_csv) {
            fprintf(stderr, "cannot write CSV files into '%s' (does the folder exist?)\n", outdir);
            return 1;
        }
        fprintf(runs_csv, "scenario,seed,mode,arrived,served,remaining,avg_wait,max_wait,"
                          "std_wait,throughput_per_hr,avg_queue_total,wasted_green_pct\n");
        fprintf(sum_csv, "scenario,metric,fixed,optimized,improvement_pct\n");
    }

    printf("Traffic Signal Simulator - fixed (%d s/phase) vs optimized "
           "(density-based, %d-%d s, gap-out)\n", cfg.fixed_green, cfg.min_green, cfg.max_green);

    if (custom) {
        run_scenario("custom", &cfg, runs, runs_csv, sum_csv);
    } else {
        int found = 0;
        for (int i = 0; i < N_SCEN; i++) {
            if (strcmp(scen, "all") && strcmp(scen, SCENARIOS[i].name)) continue;
            found = 1;
            memcpy(cfg.arrival_prob, SCENARIOS[i].p, sizeof cfg.arrival_prob);
            run_scenario(SCENARIOS[i].name, &cfg, runs, runs_csv, sum_csv);
        }
        if (!found) { fprintf(stderr, "unknown scenario '%s'\n", scen); usage(argv[0]); return 1; }
    }
    if (runs_csv) fclose(runs_csv);
    if (sum_csv)  fclose(sum_csv);
    if (outdir) printf("\nCSV written to %s/runs.csv and %s/summary.csv\n", outdir, outdir);
    return 0;
}
