#!/usr/bin/env python3
"""Measure the sampling policies on Breakwater Basin against one reference."""

import argparse
import csv
import json
import math
import random
import statistics
import subprocess
from datetime import datetime
from pathlib import Path

from compare import compare


SCENE = 3
POLICIES = ("uniform", "adaptive")
REFERENCE_SEED = 2027


def write_json(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def write_csv(path, rows):
    with path.open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


def render(args, output, policy, spp, pilot, seed):
    expected = {
        "scene": SCENE, "mode": args.mode, "sampling": policy,
        "width": args.width, "height": args.height, "bounces": args.bounces,
        "spp": spp, "pilot": pilot, "seed": seed, "device_index": args.device,
        "threads": args.threads, "batch": args.batch,
    }
    options = expected.copy()
    options["device"] = options.pop("device_index")
    options["output"] = output
    command = [str(args.exe.resolve())]
    for key, value in options.items():
        command.extend((f"--{key}", str(value)))
    subprocess.run(command, check=True)
    metrics = json.loads((output / "metrics.json").read_text(encoding="utf-8"))
    for key, value in expected.items():
        if metrics[key] != value:
            raise RuntimeError(f"{output}: unexpected {key}: {metrics[key]}")
    backend = "cpu" if args.mode == "cpu" else "hip"
    if (metrics["backend"] != backend or metrics["samples"] != args.width * args.height * spp
            or not math.isfinite(metrics["render_seconds"]) or metrics["render_seconds"] <= 0):
        raise RuntimeError(f"{output}: unexpected backend, sample count or render time")
    return metrics


def build_reference(args, root):
    previous = None
    steps = []
    spp = args.reference_start
    while True:
        output = root / "reference" / f"{spp}spp"
        metrics = render(args, output, "uniform", spp, 0, REFERENCE_SEED)
        drift = compare(previous, output)["nrmse"] if previous else None
        converged = drift is not None and drift <= args.reference_tolerance
        steps.append({"spp": spp, "render_seconds": metrics["render_seconds"],
                      "nrmse_from_previous": drift, "directory": str(output.relative_to(root))})
        write_json(root / "reference.json", {
            "tolerance": args.reference_tolerance,
            "converged": converged,
            "reference": str(output.relative_to(root)) if converged else None,
            "steps": steps,
        })
        if drift is not None:
            print(f"Reference at {spp} spp changed by {drift:.4%} NRMSE", flush=True)
        if converged:
            return output
        if 2 * spp > args.reference_max:
            raise RuntimeError("Reference reached its sample cap before converging. "
                               "See reference.json for the measured changes.")
        previous = output
        spp *= 2


def interpolate(x, x0, y0, x1, y1):
    """Interpolate linearly in log time and log error for positive endpoints."""
    if min(x, x0, x1, y0, y1) > 0:
        fraction = math.log(x / x0) / math.log(x1 / x0)
        return y0 * (y1 / y0) ** fraction
    return y0 + (x - x0) / (x1 - x0) * (y1 - y0)


def error_at_time(points, seconds):
    for index, point in enumerate(points):
        time = point["median_render_seconds"]
        if seconds == time:
            return point["median_nrmse"], "measured"
        if seconds < time:
            if index == 0:
                break
            lower = points[index - 1]
            return interpolate(seconds, lower["median_render_seconds"], lower["median_nrmse"],
                               time, point["median_nrmse"]), "interpolated"
    return None, "outside measured range"


def time_to_target(points, target):
    for index, point in enumerate(points):
        error = point["median_nrmse"]
        seconds = point["median_render_seconds"]
        if error == target:
            return seconds, "measured"
        if error < target:
            if index == 0:
                return seconds, "upper bound"
            previous = points[index - 1]
            if seconds == previous["median_render_seconds"]:
                return seconds, "upper bound"
            return interpolate(target, previous["median_nrmse"],
                               previous["median_render_seconds"], error, seconds), "interpolated"
    return None, "not reached"


def summarize(args, root, runs):
    sweep = []
    for spp in args.spp:
        for policy in POLICIES:
            group = [run for run in runs if run["spp"] == spp and run["sampling"] == policy]
            times = [run["render_seconds"] for run in group]
            errors = [run["nrmse"] for run in group]
            sweep.append({
                "spp": spp, "samples": args.width * args.height * spp, "sampling": policy,
                "median_render_seconds": statistics.median(times),
                "min_render_seconds": min(times), "max_render_seconds": max(times),
                "median_nrmse": statistics.median(errors),
                "min_nrmse": min(errors), "max_nrmse": max(errors),
            })
    curves = {policy: sorted((row for row in sweep if row["sampling"] == policy),
                             key=lambda row: row["median_render_seconds"]) for policy in POLICIES}
    first = max(points[0]["median_render_seconds"] for points in curves.values())
    last = min(points[-1]["median_render_seconds"] for points in curves.values())
    times = args.seconds
    if times is None and first <= last:
        times = sorted({first, math.sqrt(first * last), last})
    equal_time = []
    for seconds in times or []:
        for policy, points in curves.items():
            error, method = error_at_time(points, seconds)
            equal_time.append({"render_seconds": seconds, "sampling": policy,
                               "nrmse": error, "method": method})
    target = []
    for policy, points in curves.items():
        seconds, method = time_to_target(points, args.target_nrmse)
        target.append({"target_nrmse": args.target_nrmse, "sampling": policy,
                       "render_seconds": seconds, "method": method})
    write_csv(root / "equal_samples.csv", sweep)
    write_csv(root / "target_error.csv", target)
    if equal_time:
        write_csv(root / "equal_time.csv", equal_time)
    overlap = [first, last] if first <= last else None
    write_json(root / "summary.json", {
        "shared_render_time_range_seconds": overlap,
        "equal_samples": sweep, "equal_time": equal_time, "target_error": target,
    })


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--out", type=Path, help="New output directory")
    parser.add_argument("--mode", choices=("cpu", "gpu", "fixed", "hybrid"), default="gpu")
    parser.add_argument("--width", type=int, default=1280)
    parser.add_argument("--height", type=int, default=720)
    parser.add_argument("--bounces", type=int, default=5)
    parser.add_argument("--threads", type=int, default=8)
    parser.add_argument("--device", type=int, default=0)
    parser.add_argument("--batch", type=int, default=512)
    parser.add_argument("--pilot", type=int, default=4, help="Pilot spp charged to each policy")
    parser.add_argument("--spp", type=int, nargs="+", default=[16, 32, 64, 128, 256, 512])
    parser.add_argument("--repeats", type=int, default=3, help="Paired seeds per budget")
    parser.add_argument("--reference-start", type=int, default=1024)
    parser.add_argument("--reference-max", type=int, default=16384)
    parser.add_argument("--reference-tolerance", type=float, default=0.003)
    parser.add_argument("--target-nrmse", type=float, default=0.01)
    parser.add_argument("--seconds", type=float, nargs="+",
                        help="Common render times in seconds (default: three times in the overlap)")
    args = parser.parse_args()
    args.spp = sorted(set(args.spp))
    if len(args.spp) < 2 or not 2 <= args.pilot < args.spp[0]:
        parser.error("Use at least two distinct sample budgets, each above the pilot (>= 2 spp)")
    if not 2 * args.spp[-1] <= args.reference_start <= args.reference_max // 2:
        parser.error("Start the reference at >= 2x the largest test budget and allow a doubling")
    if args.reference_max > 100000 or args.repeats < 1:
        parser.error("Reference cap must be <= 100000 spp and repeats must be positive")
    if not 0 < args.reference_tolerance < args.target_nrmse < math.inf:
        parser.error("Use a positive reference tolerance below the finite target NRMSE")
    if args.seconds and any(not math.isfinite(t) or t <= 0 for t in args.seconds):
        parser.error("Common render times must be finite and positive")
    if not args.exe.is_file():
        parser.error(f"Renderer not found: {args.exe}")

    timestamp = datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    root = args.out or Path("results") / f"breakwater-quality-{timestamp}"
    root.mkdir(parents=True)
    write_json(root / "settings.json", dict(vars(args), exe=str(args.exe.resolve()),
                                           out=str(root), scene=SCENE,
                                           reference_seed=REFERENCE_SEED))
    reference = build_reference(args, root)
    # Pair policies on the same seeds and alternate the order to balance timing drift.
    seeds = random.Random(42).sample(range(3000, 2**31), args.repeats)
    pairs = [(spp, seed) for spp in args.spp for seed in seeds]
    random.Random(43).shuffle(pairs)
    runs = []
    for index, (spp, seed) in enumerate(pairs):
        for policy in POLICIES if index % 2 == 0 else reversed(POLICIES):
            output = root / "renders" / f"{spp}spp-{policy}-{seed}"
            row = render(args, output, policy, spp, args.pilot, seed)
            row["nrmse"] = compare(output, reference)["nrmse"]
            row["directory"] = str(output.relative_to(root))
            runs.append(row)
            write_json(root / "runs.json", runs)
    summarize(args, root, runs)
    print(f"Quality results: {root / 'summary.json'}")


if __name__ == "__main__":
    main()
