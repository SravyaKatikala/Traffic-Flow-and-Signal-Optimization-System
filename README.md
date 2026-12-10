# 🚦 Traffic Flow and Signal Optimization System

A C simulation of a four-way traffic intersection that compares a **fixed-time signal** with a **density-based optimized signal**, and measures how much vehicle waiting time the optimization saves.

![Fixed vs optimized average wait](results/comparison.png)

## Features
- Simulates vehicles arriving from **four directions** (North, South, East, West) with random arrivals
- Tracks queue length (vehicle density) and waiting time for every vehicle
- **Optimized signal:** assigns green time in proportion to traffic density, with gap-out to cut unnecessary waiting
- **Statistical comparison** over many random runs: mean, standard deviation, maximum, throughput, and a 95% confidence interval
- 5 built-in traffic scenarios plus custom arrival rates
- Live console view, CSV export, unit tests, and an optional plotting script

## Quick start
Requires `gcc` and `make` (Python 3 with matplotlib is optional, only for the chart).

```bash
make                 # build the simulator
./traffic            # run all scenarios, 30 random runs each
make test            # run unit tests
make results         # save results/runs.csv and results/summary.csv
python3 plot.py      # create results/comparison.png (optional)
```

### Command-line options
| Option | Meaning | Example |
|---|---|---|
| `-s <name>` | Run one scenario (default: all) | `./traffic -s heavy_ew` |
| `-r <n>` | Number of random runs (max 1000) | `./traffic -r 50` |
| `-t <sec>` | Simulated seconds per run (default 3600) | `./traffic -t 7200` |
| `-p N S E W` | Custom arrival probabilities per second | `./traffic -p 0.1 0.1 0.25 0.2` |
| `-d <sec>` | Live console demo of the optimized signal | `./traffic -d 60` |
| `-o <dir>` | Write CSV files into a folder | `./traffic -o results` |

### Scenarios
| Name | Description | N / S / E / W arrival probability |
|---|---|---|
| `balanced` | Equal traffic everywhere | 0.12 / 0.12 / 0.12 / 0.12 |
| `heavy_ew` | East-West much busier | 0.05 / 0.05 / 0.22 / 0.22 |
| `rush_hour` | Everything busy, uneven | 0.18 / 0.14 / 0.20 / 0.16 |
| `one_way` | East approach dominates | 0.04 / 0.04 / 0.25 / 0.05 |
| `light` | Quiet road | 0.03 / 0.03 / 0.04 / 0.04 |

## How it works

### Simulation model
- **1 tick = 1 second**; each run simulates 1 hour (3600 ticks).
- Each second, every direction receives a new vehicle with probability *p* (random arrivals).
- Two phases: **North-South green**, then **East-West green**, with a 3 s yellow between them.
- **Discharge physics:** 2 s start-up lost time (acceleration), then one vehicle every 2 s, which equals 1800 vehicles per hour per lane.
- **Waiting time** is the time from arrival until the vehicle crosses the stop line. Vehicles still queued when the run ends are counted with their wait so far, so an overloaded signal cannot look good by never serving anyone.

### Fixed-time controller
30 s green for each phase, whatever the traffic.

### Optimized controller
It uses the same total green budget (60 s per cycle), so the comparison is fair.

1. At the start of each green, measure the demand of each phase (the longest lane queue).
2. Compute density: `density = demand(phase) / (demand(NS) + demand(EW))`
3. Assign green time: `green = MIN_GREEN + density × (BUDGET − 2 × MIN_GREEN)`, clamped to **10–50 s** so no direction starves.
4. **Gap-out:** after the minimum green, if the green lanes have been empty for 3 s and vehicles are waiting on the other side, switch early.

### Fair statistics
Each scenario is run with the same random seeds for both controllers, so both see **identical vehicle arrivals** (a paired comparison). The program reports the per-run reduction in average wait with a 95% confidence interval and counts how many runs the optimized signal won.

## Results
Average of 30 one-hour runs with default settings:

| Scenario | Avg wait: fixed | Avg wait: optimized | Reduction |
|---|---|---|---|
| balanced | 15.9 s | 11.9 s | 25% |
| rush_hour | 25.4 s | 21.3 s | 16% |
| light | 13.0 s | 6.3 s | 51% |
| heavy_ew | 85.3 s | 10.5 s | 88% |
| one_way | 186.8 s | 10.5 s | 94% |

Sample output (`./traffic -s heavy_ew`):
```
=== Scenario: heavy_ew  (N=0.05 S=0.05 E=0.22 W=0.22, 30 runs x 3600 s) ===
  Metric                          Fixed  Optimized    Improve
  ------------------------------------------------------------
  Avg wait per vehicle (s)        85.33      10.52      87.7%
  Max wait (s)                   251.70      54.37      78.4%
  Throughput (veh/hour)         1851.50    1923.00       3.9%
  Wasted green (%)                33.60      20.57      38.8%
  Paired avg-wait reduction: 74.81 s  (95% CI 66.16 to 83.45); optimized better in 30/30 runs
```

> **Note:** in `heavy_ew` and `one_way` the fixed 30/30 signal is over-saturated (demand exceeds its capacity), so its queues keep growing and the gain is very large. The balanced and rush-hour results (16-25%) are the more typical case. In busy traffic the optimized signal can waste slightly more green, because it deliberately gives long greens to the busy side.

## Project structure
```
traffic_sim/
├── traffic.h     # constants, structs (Lane, Config, Metrics), prototypes
├── queue.c       # circular FIFO queue per lane (stores arrival times)
├── sim.c         # arrival generator, both signal controllers, metrics
├── stats.c       # mean and standard deviation helpers
├── main.c        # scenarios, multi-run comparison, CSV output
├── tests.c       # unit tests
├── Makefile
├── plot.py       # optional chart from summary.csv
└── results/      # generated CSV files and chart
```

## Testing
`make test` checks that:
- the queue is FIFO and handles empty and full cases
- no vehicle is lost (`arrived = served + remaining`)
- runs are reproducible for the same seed
- both controllers see the same arrivals
- an empty road gives zero wait
- the optimized signal beats the fixed one on uneven traffic

## Assumptions and limitations
- One lane per approach; no turning movements, pedestrians, or emergency vehicles
- All vehicles are identical; no variable speeds or vehicle lengths
- Arrivals are random with a constant rate during a run

## Possible extensions
- Webster's formula for optimal cycle length
- Left-turn phases and emergency-vehicle priority
- Multiple connected intersections
- Time-varying arrival rates (morning and evening peaks)

## Skills demonstrated
C programming · data structures (circular queue) · discrete-event simulation · optimization · statistics (mean, standard deviation, confidence intervals) · modular code design · unit testing
