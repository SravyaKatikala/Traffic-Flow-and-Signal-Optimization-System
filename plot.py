"""Optional: plot results/summary.csv  ->  results/comparison.png
Run:  make results && python3 plot.py        (needs matplotlib)"""
import csv
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

rows = [r for r in csv.DictReader(open("results/summary.csv"))
        if r["metric"] == "Avg wait per vehicle (s)"]
names = [r["scenario"] for r in rows]
fixed = [float(r["fixed"]) for r in rows]
opt = [float(r["optimized"]) for r in rows]

x = range(len(names))
w = 0.38
plt.figure(figsize=(8, 4.5))
plt.bar([i - w / 2 for i in x], fixed, w, label="Fixed (30 s / 30 s)")
plt.bar([i + w / 2 for i in x], opt, w, label="Optimized")
plt.xticks(list(x), names)
plt.ylabel("Average wait per vehicle (s)")
plt.title("Fixed-time vs optimized traffic signal (mean of 30 runs)")
plt.legend()
plt.tight_layout()
plt.savefig("results/comparison.png", dpi=150)
print("saved results/comparison.png")
