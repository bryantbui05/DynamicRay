"""Measure the scaling and mode comparisons for the DynamicRay report."""

import argparse
import json
from pathlib import Path
import platform
import random
import subprocess
from tempfile import TemporaryDirectory

from compare import compare


SIZES = ((160, 90), (320, 180), (640, 360))
THREADS = (1, 2, 4, 6, 8, 12)
MODES = ("cpu", "gpu", "fixed", "hybrid")
REPEATS = 3


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--proposal", action="store_true",
                        help="Run the five-repeat, three-scene proposal experiment")
    args = parser.parse_args()
    if args.out.exists():
        parser.error(f"Output already exists: {args.out}")
    args.out.parent.mkdir(parents=True, exist_ok=True)

    mode_baselines = (("cpu", 1), ("cpu", 6), ("gpu", 6), ("fixed", 6), ("hybrid", 6))
    configurations = [
        (width, height, mode, threads)
        for width, height in SIZES
        for mode, threads in mode_baselines
    ]
    configurations.extend(
        (*SIZES[-1], "cpu", threads) for threads in THREADS if threads not in (1, 6)
    )
    scenes = (0, 1, 2) if args.proposal else (3,)
    repeats = 5 if args.proposal else REPEATS
    if args.proposal:
        configurations = [(1280, 720, mode, 6) for mode in MODES]
    jobs = [(scene, setting, repeat) for scene in scenes
            for setting in configurations for repeat in range(repeats)]
    random.Random(42).shuffle(jobs)
    results = {
        "platform": platform.platform(),
        "processor": platform.processor(),
        "configuration": {"spp": 64 if args.proposal else 32, "pilot": 4, "bounces": 5,
                          "sampling": "adaptive", "batch": 256 if args.proposal else 128,
                          "cpu_fraction": 0.25,
                          "device": 0, "seed": 42},
        "references": [],
        "runs": [],
    }

    def render(scene, setting, output, **overrides):
        width, height, mode, threads = setting
        settings = dict(results["configuration"], scene=scene, width=width, height=height,
                        mode=mode, threads=threads, output=output)
        settings.update(overrides)
        command = [str(args.exe.resolve())]
        for key, value in settings.items():
            command.extend((f"--{key.replace('_', '-')}", str(value)))
        subprocess.run(command, check=True)
        row = json.loads((output / "metrics.json").read_text())
        expected_backend = "cpu" if mode == "cpu" else "hip"
        if row["backend"] != expected_backend:
            raise RuntimeError(f"Expected {expected_backend}, got {row['backend']}")
        return row

    with TemporaryDirectory(prefix="dynamicray-report-", dir=args.out.parent) as temporary:
        work = Path(temporary)
        if args.proposal:
            for scene in scenes:
                results["references"].append(
                    render(scene, (1280, 720, "gpu", 6), work / f"reference-{scene}",
                           spp=2048, pilot=0, sampling="uniform", seed=2027)
                )
        for mode in MODES:
            render(scenes[0], (96, 64, mode, 6), work / "warmup")
        for scene, setting, repeat in jobs:
            output = work / "render"
            row = render(scene, setting, output)
            if args.proposal:
                row["reference_nrmse"] = compare(output, work / f"reference-{scene}")["nrmse"]
            results["runs"].append(dict(row, repeat=repeat))
    with args.out.open("x", encoding="utf-8") as stream:
        json.dump(results, stream, indent=2)
        stream.write("\n")


if __name__ == "__main__":
    main()
