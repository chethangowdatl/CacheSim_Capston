import csv
import os
from collections import defaultdict
import matplotlib.pyplot as plt


def load_results(csv_path: str):
    data = defaultdict(lambda: defaultdict(list))
    with open(csv_path, newline="", encoding="utf-8") as f:
        reader = csv.DictReader(f)
        for row in reader:
            trace = row["trace"]
            policy = row["policy"]
            size = int(row["cache_size"])
            mean_hr = float(row["mean_hit_ratio"]) * 100.0
            std_hr = float(row["std_hit_ratio"]) * 100.0
            data[trace][policy].append((size, mean_hr, std_hr))
    for trace in data:
        for policy in data[trace]:
            data[trace][policy].sort(key=lambda x: x[0])
    return data


def plot_all(csv_path: str = "results/experiment_results.csv", out_dir: str = "results"):
    os.makedirs(out_dir, exist_ok=True)
    data = load_results(csv_path)

    styles = {
        "FIFO": {"color": "#64748b", "marker": "s", "linestyle": "--"},
        "LRU": {"color": "#2563eb", "marker": "o", "linestyle": "-"},
        "LFU": {"color": "#d97706", "marker": "^", "linestyle": "-."},
        "Adaptive": {"color": "#059669", "marker": "D", "linestyle": "-"},
    }

    traces = ["Uniform", "Zipf", "Bursty", "Looping", "Mixed"]

    # Individual plot per trace with +/- 1 std shaded band
    for trace in traces:
        if trace not in data:
            continue
        fig, ax = plt.subplots(figsize=(7, 4.5), dpi=150)
        for policy, style in styles.items():
            if policy in data[trace]:
                pts = data[trace][policy]
                xs = [p[0] for p in pts]
                ys = [p[1] for p in pts]
                stds = [p[2] for p in pts]
                ax.plot(xs, ys, label=policy, linewidth=2, markersize=6, **style)
                ax.fill_between(
                    xs,
                    [max(0.0, y - s) for y, s in zip(ys, stds)],
                    [min(100.0, y + s) for y, s in zip(ys, stds)],
                    color=style["color"],
                    alpha=0.14,
                )
        ax.set_title(f"Cache Hit Ratio vs. Cache Size ({trace}, 10 seeds)", fontsize=12, fontweight="bold")
        ax.set_xlabel("Cache Capacity (entries)")
        ax.set_ylabel("Hit Ratio (% mean +/- 1 std)")
        ax.set_ylim(-2, 105)
        ax.grid(True, linestyle=":", alpha=0.6)
        ax.legend(frameon=True)
        fig.tight_layout()
        fig.savefig(os.path.join(out_dir, f"curve_{trace.lower()}.png"))
        plt.close(fig)

    # Combined 2x3 summary grid (5 workloads + 1 empty/legend or 5 subplots)
    fig, axes = plt.subplots(2, 3, figsize=(14, 8), dpi=150)
    for ax, trace in zip(axes.flat, traces):
        if trace not in data:
            continue
        for policy, style in styles.items():
            if policy in data[trace]:
                pts = data[trace][policy]
                xs = [p[0] for p in pts]
                ys = [p[1] for p in pts]
                stds = [p[2] for p in pts]
                ax.plot(xs, ys, label=policy, linewidth=2, markersize=5, **style)
                ax.fill_between(
                    xs,
                    [max(0.0, y - s) for y, s in zip(ys, stds)],
                    [min(100.0, y + s) for y, s in zip(ys, stds)],
                    color=style["color"],
                    alpha=0.14,
                )
        ax.set_title(f"{trace} Workload", fontsize=11, fontweight="bold")
        ax.set_xlabel("Cache Capacity")
        ax.set_ylabel("Hit Ratio (%)")
        ax.set_ylim(-2, 105)
        ax.grid(True, linestyle=":", alpha=0.6)
        ax.legend(fontsize=8.5, frameon=True)

    axes.flat[-1].axis("off")
    fig.suptitle("CacheSim: Replacement Policy Comparison (10-Seed Mean +/- 1 Std)", fontsize=13, fontweight="bold")
    fig.tight_layout(rect=[0, 0, 1, 0.95])
    fig.savefig(os.path.join(out_dir, "all_workloads.png"))
    plt.close(fig)
    print(f"Saved plots to {out_dir}/")


if __name__ == "__main__":
    plot_all()
