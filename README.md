# DynamicRay - AMD HIP / local-laptop edition

The GPU backend is ported to AMD HIP. The CPU renderer, adaptive sampling, hybrid
queue scheduler, all three scenes and four execution modes are retained. Local
Python scripts replace the TACC/Slurm workflow. You do not need CUDA or TACC.

**Hardware requirement:** the laptop must have an AMD GPU supported by the chosen
HIP SDK/ROCm release on its operating system. Having a Ryzen CPU alone does not
establish GPU compatibility. Some laptop GPUs and integrated Radeon GPUs are not
supported. The exact GPU model and OS still need to be confirmed for your friend.

**Validation status:** Linux CPU rendering, concurrent scheduler tests, and the
CPU local benchmark/plot workflow passed here. This environment has no AMD GPU,
HIP compiler, Windows installation or CMake. HIP compilation/execution, Windows
builds, and AMD speedups therefore remain unverified. Treat this as a source port
ready for target-machine validation, not a prebuilt executable or confirmed laptop
compatibility.

## Install prerequisites

- Python 3.9+ and the packages in `requirements.txt`.
- For AMD GPU execution: AMD GPU driver and ROCm/HIP SDK appropriate to your GPU
  and operating system, including `hipcc` and an OpenMP runtime.
- For CPU-only execution: a C++17 compiler with OpenMP. Linux can use g++ directly.
  Windows uses CMake 3.21+ and Visual Studio C++ Build Tools with OpenMP.

On Windows, use a Visual Studio x64 developer terminal with the HIP SDK available
on PATH. HIP compilation also needs the Microsoft C++ headers/libraries provided
by Build Tools. If `hipcc` is not on PATH, the builder checks `HIP_PATH` and
`ROCM_PATH`, or accepts an explicit `--hipcc` path. Driver/SDK installation cannot
be replaced by installing Python packages.

Check the official matrix before spending time installing:

- AMD GPU/Windows HIP SDK support: https://rocm.docs.amd.com/projects/radeon-ryzen/en/latest/docs/shared/hipsdk/reference/system-requirements.html
- AMD ROCm installation/support documentation: https://rocm.docs.amd.com/

## Build and test locally

From the extracted `DynamicRay_AMD` folder, on Linux or in a Windows developer
terminal (use `python3` instead of `python` on Linux if required):

```text
python -m pip install -r requirements.txt
python scripts/build_amd.py
python scripts/run_local.py --profile smoke --threads 4
```

The builder forces `HIP_PLATFORM=amd`, uses C++17 and OpenMP, and compiles
`src/main.cpp` plus `src/gpu_hip.cpp`. It disables float contraction for comparison
with the CPU implementation. No CUDA file is compiled on this path.

The local runner first lists available HIP GPUs, validates numerical consistency,
then renders three scenes with both uniform and adaptive sampling and all four
execution modes. It saves a timestamped directory under `results/`, with a log,
`summary.csv`, `runs.json`, `performance.png`, and the underlying rendered images.
It checks backend labels to reject accidental use of the CUDA or mock backend.

A failure during GPU discovery/validation stops the run. GPU modes never silently
run on the CPU. CPU-only measurements are labeled as CPU-only.

## Select the actual GPU

Linux:

```bash
./build-hip/dynamicray --list-devices
python3 scripts/run_local.py --profile smoke --threads 4 --device 0
```

Windows PowerShell:

```powershell
.\build-hip\dynamicray.exe --list-devices
python scripts/run_local.py --profile smoke --threads 4 --device 0
```

If more than one HIP GPU is present, select the displayed index of the GPU you
want. GPU indices respect runtime device visibility. They need not match labels
shown in Windows Task Manager.

An explicit build target is optional, and must match the real hardware:

```text
python scripts/build_amd.py --arch gfx1101
```

That target is only an example. Do not use a guessed architecture or an override
to pretend an unsupported GPU is supported. If architecture auto-detection fails,
identify the actual target from HIP device/system tools or the official GPU matrix.

## Render Breakwater Basin

Scene 3 is an original coastal island with textured grass, sand, dirt, basalt,
weathered metal and timber, plus reflective water and shoreline foam. Tide Runner
waves from the jetty, Ridge Scout surveys the trail, and Relay Tech checks a
tablet outside the station. A paper-fringe loot llama sits near the shore,
and a balloon-lift battle bus crosses above the island. Three towers rise over
the central trail, eight supply chests are scattered around the map, and Banana
Ranger patrols the beach. An offshore violet storm bank and forked lightning
fill the horizon. Polished hardware, glazing, and wet shoreline surfaces
reflect the sky and nearby objects. The scene runs in CPU, GPU, fixed or hybrid mode.

From the project folder in PowerShell, after building the HIP executable:

```powershell
$env:Path = "$env:HIP_PATH\bin;$env:Path"
.\build-hip\dynamicray.exe --scene 3 --mode gpu --width 1920 --height 1080 --spp 64 --output results/breakwater
python -c "from PIL import Image; Image.open('results/breakwater/image.ppm').save('results/breakwater/image.png')"
```

The CLI writes `image.ppm` along with its usual sampling and performance files.
Use `--mode cpu` for a CPU render. To rebuild the bundled geometry and textures
after editing the scene, run `node scripts/build_breakwater.mjs`.

## Measure Breakwater image quality

Run from the project folder with the HIP runtime on PATH:

```powershell
$env:Path = "$env:HIP_PATH\bin;$env:Path"
python scripts/quality.py --exe build-hip/dynamicray.exe
```

The run uses the Breakwater reflection camera at 1280×720 with five bounces.
All renders use the same execution mode. GPU is the default. A uniform reference
with no pilot uses a seed independent of the test renders. Its sample count
doubles until the change from the previous image is within 0.3% NRMSE. If the
reference reaches the configured cap without converging, the run saves the
convergence history and stops before comparing the policies.

The sweep measures both policies at 16–512 total spp with three paired seeds
per budget. The four pilot samples per pixel count toward each policy's budget.
Quality is measured as the RMSE of the linear RGB channels divided by the RMS of
the same channels in the final reference image. The run saves each render and
writes these comparisons under `results/breakwater-quality-<timestamp>/`:

- `equal_samples.csv` gives median NRMSE and render time at each measured budget.
- `equal_time.csv` gives NRMSE at shared render times. Pass `--seconds` to choose
  those times.
- `target_error.csv` gives the first estimated time to reach the chosen NRMSE
  (1% by default, configurable with `--target-nrmse`).

Equal-time and time-to-target estimates interpolate between adjacent measured
medians in log time and log NRMSE. They use the renderer's `render_seconds`,
which includes pilot and allocation work and excludes scene setup and file
output. The run reports out-of-range times and unreached targets explicitly.
Use `--help` to see the options for execution mode, budget sweep and reference caps.

## Workload sizes

```text
python scripts/run_local.py --profile standard --threads 4
python scripts/run_local.py --profile large --threads 4
```

| Profile | Resolution | Total spp | Repeats | GPU tiles/batch |
| --- | --- | ---: | ---: | ---: |
| smoke | 320x180 | 32 | 3 | 64 |
| standard | 1280x720 | 64 | 5 | 256 |
| large | 2560x1440 | 256 | 5 | 512 |

Every GPU profile tests CPU, GPU, fixed and hybrid modes, both policies, and all
three scenes. Start with smoke on a laptop. Large runs write substantial image
and per-pixel data and can take significantly longer. A100 tuning choices and
speedups do not transfer automatically to a mobile Radeon. Keep the laptop's power
mode, cooling and CPU thread budget consistent across comparisons.

Tune batches independently for GPU-only and hybrid if needed:

```text
python scripts/tune.py --exe build-hip/dynamicray --threads 4 --width 640 --height 360 --out tuning-local
python scripts/benchmark.py --exe build-hip/dynamicray --threads 4 --width 640 --height 360 --tuning tuning-local/tuning.json --out results-tuned
```

On Windows pass `build-hip/dynamicray.exe` as the executable instead. The local
runner chooses the suffix automatically; direct script commands use the exact
path supplied. All benchmark/reference/tuning scripts accept `--device`.

## CPU-only alternative

This tests the project on an AMD CPU or a laptop without supported HIP graphics.
It does not test GPU/hybrid performance.

```text
python scripts/build_amd.py --backend cpu
python scripts/run_local.py --backend cpu --profile smoke --threads 4
```

## CMake alternative (Linux HIP)

CMake native HIP language needs a compatible ROCm installation. Configure the
ROCm prefix as required by its installation location. CMake's HIP compiler is the
ROCm Clang compiler, not the hipcc wrapper; do not set CMAKE_HIP_COMPILER=hipcc.

```bash
cmake -S . -B build-hip-cmake -DDR_BACKEND=HIP -DCMAKE_BUILD_TYPE=Release
cmake --build build-hip-cmake -j 4
ctest --test-dir build-hip-cmake --output-on-failure
python3 scripts/run_local.py --exe build-hip-cmake/dynamicray --profile smoke --threads 4
```

Set `-DCMAKE_HIP_ARCHITECTURES=<actual gfx target>` if necessary. On Windows,
use `build_amd.py` for HIP instead of native CMake HIP language. CPU CMake builds
use `-DDR_BACKEND=CPU` on either OS. The old NVIDIA implementation is retained as
an optional source backend, built with `-DDR_BACKEND=CUDA`; it is not needed by HIP.

## What the project does

1. Generate a scene and divide its image into 16x16 tiles.
2. Render four pilot samples/pixel, using the chosen execution mode.
3. Estimate tile noise from per-pixel sample brightness variance; allocate the
   remaining fixed sample budget proportionally to standard deviation plus a floor.
4. Render production samples. The hybrid queue gives the GPU batches from the
   expensive end and CPU workers individual small tasks from the other end.
5. Workers estimate throughput and decline CPU tasks predicted to create a tail.
6. Merge disjoint tile results, average each pixel by its own sample count, and
   save the image, sample heatmap, device-work map, and measurements.

Pilot samples count toward work but are not reused in the final image. The CPU
and GPU share the geometry, integrator and RNG. Four pilot samples can miss rare
mirror paths. Adaptive sampling quality and hardware speedup must both be checked;
correct CPU/GPU agreement is not the same as convergence to a reference image.

## Files and metrics

`src/gpu_hip.cpp` implements real HIP kernels, scene/device buffers, pinned host
staging, asynchronous stream copies and event timing. `src/core.hpp` enables shared
host/device code under HIP and CUDA. `src/main.cpp` contains the scheduler and
records `backend` (`cpu`, `hip`, or optional `cuda`), `device_index`, device name,
render time, ray throughput, transfer time, actual CPU fraction and CPU tail time.

- `summary.csv`: repeated-run medians and time reductions.
- `runs.json`: all individual settings and measurements, including backend/device.
- `performance.png`: mode comparisons within each sampling policy.
- `run.log`: local driver output and errors.
- Per-render `image.ppm`, `samples.ppm`, `devices.ppm`, `linear.bin`, `samples.csv`
  and `metrics.json`: rendered/diagnostic output.

Convert a specific render's PPMs to PNG using:

```text
python scripts/visualize.py results/YOUR_RUN/scene0_adaptive_hybrid_0
```

The desired >=25% CPU and >=5% GPU time reductions remain experimental targets.
No AMD benchmark numbers are included or claimed in this package.
