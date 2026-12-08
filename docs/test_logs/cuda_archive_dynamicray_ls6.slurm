#!/bin/bash
#SBATCH -J dynamicray-v2
#SBATCH -A TRA25006
#SBATCH -p gpu-a100
#SBATCH -N 1
#SBATCH -n 1
#SBATCH --cpus-per-task=16
#SBATCH -t 02:00:00
#SBATCH -o dynamicray-v2-%j.log

# Submit FROM the updated DynamicRay project root:
#   sbatch dynamicray_ls6.slurm
# Load the same compiler/CUDA/CMake/Python modules that worked interactively
# BEFORE submitting. LS6 propagates that environment into the batch job.
# No --gres, --gpus-per-task or --mem directives: LS6 does not support them.
# This runs one renderer process at a time on one visible A100, with 16 CPU workers.

set -euo pipefail
trap 'printf "FAILED at line %s (exit %s). See the job log and partial scratch outputs.\n" "$LINENO" "$?" >&2' ERR

PROJECT_DIR="${SLURM_SUBMIT_DIR:?Submit this file with sbatch from the DynamicRay root}"
RESULTS="${SCRATCH:?TACC SCRATCH must be set}/dynamicray-v2-${SLURM_JOB_ID:?Missing Slurm job ID}"
THREADS="${SLURM_CPUS_PER_TASK:-16}"
BATCH=1024

export OMP_NUM_THREADS="$THREADS"
export OMP_PROC_BIND=close
export OMP_PLACES=cores
export OMP_WAIT_POLICY=PASSIVE
export PYTHONUNBUFFERED=1
export MPLBACKEND=Agg
# Respect any scheduler-provided visibility; otherwise use only GPU 0.
export CUDA_VISIBLE_DEVICES="${CUDA_VISIBLE_DEVICES:-0}"

for tool in cmake nvcc python3 nvidia-smi; do
    if ! command -v "$tool" >/dev/null 2>&1; then
        printf 'Missing %s. Load your working modules before sbatch.\n' "$tool" >&2
        exit 1
    fi
done
for required in CMakeLists.txt src/main.cpp scripts/benchmark.py scripts/validate_gpu.py tests/core_tests.cpp; do
    if [[ ! -f "$PROJECT_DIR/$required" ]]; then
        printf 'Missing %s: submit from the updated DynamicRay project root.\n' "$required" >&2
        exit 1
    fi
done
if ! grep -q 'dynamicray-2' "$PROJECT_DIR/src/main.cpp"; then
    printf 'This is not the DynamicRay 2 source. Extract the updated project first.\n' >&2
    exit 1
fi
python3 -c 'import numpy, matplotlib; from PIL import Image'

mkdir -p "$RESULTS/source"
printf 'Job: %s\nNode: %s\nResults: %s\n' "$SLURM_JOB_ID" "$(hostname)" "$RESULTS"

# Freeze source for reproducibility and use a private build to avoid conflicts
# with interactive builds or other jobs. All large artifacts go to scratch.
cp -a "$PROJECT_DIR/src" "$PROJECT_DIR/scripts" "$PROJECT_DIR/tests" \
      "$PROJECT_DIR/CMakeLists.txt" "$RESULTS/source/"
if [[ -f "$PROJECT_DIR/requirements.txt" ]]; then
    cp "$PROJECT_DIR/requirements.txt" "$RESULTS/source/"
fi
cp "${BASH_SOURCE[0]}" "$RESULTS/submitted-job.slurm"
{
    date -Is
    hostname
    if type module >/dev/null 2>&1; then module list; fi
    nvcc --version
    cmake --version
    python3 --version
    nvidia-smi
    printf 'CPU workers: %s\nBatch: %s\nCUDA_VISIBLE_DEVICES: %s\n' \
           "$THREADS" "$BATCH" "$CUDA_VISIBLE_DEVICES"
} > "$RESULTS/environment.txt" 2>&1
cat "$RESULTS/environment.txt"

cd "$RESULTS/source"
cmake -S . -B "$RESULTS/build" \
    -DDR_CUDA=ON \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CUDA_COMPILER="$(command -v nvcc)" \
    -DCMAKE_CUDA_ARCHITECTURES=80
cmake --build "$RESULTS/build" -j "$THREADS"
ctest --test-dir "$RESULTS/build" --output-on-failure
EXE="$RESULTS/build/dynamicray"

# Stop on a correctness failure before spending time on large benchmarks.
python3 scripts/validate_gpu.py --exe "$EXE"

# Same seed, core count, tile size, bounce cap and batch size across modes.
# Both uniform/adaptive sampling and all three scenes are tested in every case.
# Baseline includes CPU and fixed split; larger cases isolate GPU versus hybrid.
while read -r name width height spp repeats scope; do
    OUT="$RESULTS/$name"
    if [[ "$scope" == all ]]; then
        MODES=(cpu gpu fixed hybrid)
    else
        MODES=(gpu hybrid)
    fi
    printf '\nStarting %s: %sx%s, %s spp, %s repeats\n' \
           "$name" "$width" "$height" "$spp" "$repeats"
    python3 scripts/benchmark.py \
        --exe "$EXE" \
        --modes "${MODES[@]}" \
        --width "$width" --height "$height" \
        --spp "$spp" --threads "$THREADS" \
        --batch "$BATCH" --repeats "$repeats" \
        --out "$OUT"

    # Plot summaries without converting every repeated render into extra PNGs.
    mkdir -p "$OUT/charts"
    cp "$OUT/summary.json" "$OUT/charts/summary.json"
    python3 scripts/visualize.py "$OUT/charts"
    cp "$OUT/charts/performance.png" "$OUT/performance.png"
done <<'CASES'
720p_64spp 1280 720 64 5 all
720p_256spp 1280 720 256 7 gpu_hybrid
1440p_64spp 2560 1440 64 7 gpu_hybrid
1440p_256spp 2560 1440 256 7 gpu_hybrid
CASES

# One compact file comparing all sizes, suitable for uploading for analysis.
python3 - "$RESULTS" <<'PY'
import csv,json,pathlib,sys
root=pathlib.Path(sys.argv[1]);rows=[]
for case in ['720p_64spp','720p_256spp','1440p_64spp','1440p_256spp']:
    records=json.loads((root/case/'runs.json').read_text())
    first=records[0]
    for summary in json.loads((root/case/'summary.json').read_text()):
        rows.append(dict(case=case,width=first['width'],height=first['height'],
                         spp=first['spp'],**summary))
keys=['case','width','height','spp']+sorted(set().union(*(r.keys() for r in rows))-{'case','width','height','spp'})
with (root/'comparison.csv').open('w',newline='') as f:
    w=csv.DictWriter(f,fieldnames=keys);w.writeheader();w.writerows(rows)
print('\nHybrid median render-time reductions versus GPU-only:')
for r in rows:
    if r['mode']=='hybrid':
        print(f"{r['case']:16s} {r['sampling']:8s} scene={r['scene']} "
              f"reduction={r['time_reduction_vs_gpu']:.2%}, "
              f"CPU fraction={r['median_cpu_fraction']:.1%}, "
              f"CPU tail={r['median_cpu_tail_ms']:.3f} ms")
print('\nCombined results:',root/'comparison.csv')
PY

printf '\nCOMPLETE. Results: %s\n' "$RESULTS"
printf 'Upload comparison.csv and the largest case summary.csv/runs.json for analysis.\n'
