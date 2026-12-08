"""Plot the figures cited by the DynamicRay report."""

import argparse
import csv
import json
from pathlib import Path
from statistics import median

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.ticker import FuncFormatter


def save(fig, output, filename):
    fig.savefig(output / filename, dpi=180, bbox_inches="tight")
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--performance", type=Path, required=True)
    parser.add_argument("--quality", type=Path, help="Path to equal_samples.csv")
    parser.add_argument("--out", type=Path, required=True)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    rows = json.loads(args.performance.read_text(encoding="utf-8"))["runs"]
    sizes = sorted({(row["width"], row["height"]) for row in rows})
    largest = sizes[-1]

    def runs(mode, threads, size):
        return [row for row in rows if row["mode"] == mode and row["threads"] == threads
                and (row["width"], row["height"]) == size]

    def median_time(*settings):
        return median(row["render_seconds"] for row in runs(*settings))

    threads = sorted({row["threads"] for row in rows if row["mode"] == "cpu"})
    serial = median_time("cpu", 1, largest)
    fig, ax = plt.subplots(figsize=(6.8, 3.1), layout="constrained")
    ax.plot(threads, threads, "--", color="0.5", label="Ideal")
    ax.plot(threads, [serial / median_time("cpu", n, largest) for n in threads],
            "o-", color="black", label="Measured")
    ax.set(xlabel="OpenMP threads", ylabel="Speedup over 1 thread (×)", xticks=threads,
           ylim=(0, max(threads) + 1))
    ax.grid(axis="y", alpha=.25)
    ax.legend(frameon=False)
    save(fig, args.out, "cpu-scaling.png")

    fig, ax = plt.subplots(figsize=(6.8, 3.3), layout="constrained")
    pixels = [width * height / 1000 for width, height in sizes]
    for label, mode, n, style in (
        ("CPU, 1 thread", "cpu", 1, "o-"), ("CPU, 6 threads", "cpu", 6, "s--"),
        ("GPU only", "gpu", 6, "^:"), ("Fixed split", "fixed", 6, "D-."),
        ("Dynamic hybrid", "hybrid", 6, "x-"),
    ):
        ax.plot(pixels, [median_time(mode, n, size) for size in sizes],
                style, color="black", label=label)
    ax.set(xlabel="Image resolution (pixels, width × height)", ylabel="Render time (s)",
           xscale="log", yscale="log", xticks=pixels)
    ax.set_xticklabels([f"{w}×{h}" for w, h in sizes])
    ax.set_yticks([.1, .3, 1, 3, 10])
    ax.yaxis.set_major_formatter(FuncFormatter(lambda value, _: f"{value:g}"))
    ax.minorticks_off()
    ax.grid(axis="y", alpha=.25)
    ax.legend(frameon=False, ncols=2)
    save(fig, args.out, "render-size.png")

    hybrid = sorted(runs("hybrid", 6, largest), key=lambda row: row["render_seconds"])
    row = hybrid[len(hybrid) // 2]
    setup = row["setup_seconds"]
    kernel = row["gpu_kernel_ms"] / 1000
    copies = row["transfer_ms"] / 1000
    gpu_host = row["gpu_wall_seconds"] - kernel - copies
    join = row["cpu_tail_seconds"]
    other = row["render_seconds"] - row["gpu_wall_seconds"] - join
    fig, ax = plt.subplots(figsize=(7, 2.8), layout="constrained")
    start = 0
    for label, duration, hatch in (
        ("Setup", setup, "//"), ("GPU kernels", kernel, ""),
        ("H2D + D2H", copies, ".."), ("GPU submit / merge", gpu_host, "xx"),
        ("CPU join", join, "\\\\"), ("Other host / scheduling", other, "oo"),
    ):
        ax.barh(0, duration, left=start, height=.46, edgecolor="0.15",
                facecolor="0.25" if label == "GPU kernels" else "white",
                hatch=hatch, label=label)
        start += duration
    ax.set(xlabel="Setup + render time (s)", yticks=[], ylim=(-.65, .65), xlim=(0, start * 1.04))
    ax.legend(loc="upper center", bbox_to_anchor=(.5, -.36), ncols=3, frameon=False)
    save(fig, args.out, "hybrid-phases.png")

    if args.quality:
        with args.quality.open(newline="", encoding="utf-8") as stream:
            sweep = list(csv.DictReader(stream))
        fig, ax = plt.subplots(figsize=(6.8, 3.2), layout="constrained")
        for policy, style in (("uniform", "o--"), ("adaptive", "s-")):
            points = [point for point in sweep if point["sampling"] == policy]
            ax.plot([float(p["median_render_seconds"]) for p in points],
                    [100 * float(p["median_nrmse"]) for p in points],
                    style, color="black", label=policy.capitalize())
        ax.axhline(1, color="0.5", linestyle=":", label="1% target")
        ax.set(xlabel="Render time (s)", ylabel="Linear RGB NRMSE (%)",
               xscale="log", yscale="log")
        ax.set_xticks([.5, 1, 2, 5, 10, 20])
        ax.set_yticks([.5, .75, 1, 1.5, 2, 3])
        decimal = FuncFormatter(lambda value, _: f"{value:g}")
        ax.xaxis.set_major_formatter(decimal)
        ax.yaxis.set_major_formatter(decimal)
        ax.minorticks_off()
        ax.grid(axis="y", alpha=.25)
        ax.legend(frameon=False)
        save(fig, args.out, "quality-time.png")


if __name__ == "__main__":
    main()
