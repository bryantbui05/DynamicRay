#!/bin/bash
#SBATCH -J dynamicray-memcheck
#SBATCH -A TRA25006
#SBATCH -p gpu-a100-small
#SBATCH -N 1
#SBATCH -n 1
#SBATCH --cpus-per-task=4
#SBATCH -t 01:00:00
#SBATCH -o dynamicray-memcheck-%j.log

# Submit from the DynamicRay root. CUDA_MODULE can override cuda/12.8.
set -euo pipefail

project_dir="${SLURM_SUBMIT_DIR:?Submit from the DynamicRay project root}"
job_dir="${SCRATCH:?TACC SCRATCH is not set}/dynamicray-memcheck-${SLURM_JOB_ID:?Missing Slurm job ID}"
mkdir -p "$job_dir"
run_dir="$(mktemp -d "$job_dir/run.XXXXXX")"
mkdir "$run_dir/source" "$run_dir/cases"

finish() {
    local status=$?
    if (( status != 0 )); then
        printf '\nFAILED: CUDA memcheck job exited with status %s.\n' "$status" >&2
    fi
    printf 'Scratch results: %s\n' "$run_dir"
    exit "$status"
}
trap finish EXIT

if [[ ! -f "$project_dir/CMakeLists.txt" || ! -f "$project_dir/src/gpu.cu" ||
      ! -f "$project_dir/assets/breakwater.drc" ]]; then
    printf 'Submit from the DynamicRay root containing the CUDA source and scene asset.\n' >&2
    exit 1
fi

module load gcc "${CUDA_MODULE:-cuda/12.8}"
if ! command -v cmake >/dev/null; then module load cmake; fi
for tool in cmake nvcc compute-sanitizer nvidia-smi python3; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Missing %s. Load the tool on Lonestar6 before submitting.\n' "$tool" >&2
        exit 1
    fi
done

{
    printf 'Job: %s\nNode: %s\n' "$SLURM_JOB_ID" "$(hostname)"
    date -Is
    module list
    if command -v git >/dev/null; then git -C "$project_dir" rev-parse HEAD || true; fi
    nvidia-smi -L
    nvcc --version
    cmake --version
    compute-sanitizer --version
} 2>&1 | tee "$run_dir/environment.txt"

cp -a "$project_dir/CMakeLists.txt" "$project_dir/src" "$project_dir/assets" "$run_dir/source/"
cd "$run_dir/source"
cmake -S . -B "$run_dir/build" \
    -DDR_BACKEND=CUDA -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_CUDA_COMPILER="$(command -v nvcc)" \
    -DCMAKE_CUDA_ARCHITECTURES=80 -DCMAKE_CUDA_FLAGS=-lineinfo
cmake --build "$run_dir/build" --parallel 4

exe="$run_dir/build/dynamicray"
"$exe" --list-devices | tee -a "$run_dir/environment.txt"
export OMP_NUM_THREADS=4
export OMP_DYNAMIC=FALSE

for scene in 0 1 2 3; do
    for policy in uniform adaptive; do
        for mode in gpu fixed hybrid; do
            name="scene${scene}-${policy}-${mode}"
            output="$run_dir/cases/$name"
            log="$run_dir/cases/$name.log"
            printf '\nCUDA memcheck: %s | 129 x 97, 32 spp, seed 42\n' "$name"
            compute-sanitizer --tool memcheck --error-exitcode 66 "$exe" \
                --device 0 --scene "$scene" --mode "$mode" --sampling "$policy" \
                --width 129 --height 97 --spp 32 --pilot 4 --bounces 5 --seed 42 \
                --threads 4 --batch 8 --cpu-fraction 0.25 --output "$output" \
                2>&1 | tee "$log"
            if ! grep -Eq 'ERROR SUMMARY:[[:space:]]+0 errors([[:space:]]|$)' "$log"; then
                printf 'No clean memcheck summary for %s. See %s.\n' "$name" "$log" >&2
                exit 1
            fi
            python3 - "$output/metrics.json" <<'PY'
import json
import sys
from pathlib import Path

metrics = json.loads(Path(sys.argv[1]).read_text())
if metrics["backend"] != "cuda" or metrics["gpu_samples"] <= 0:
    raise SystemExit("Expected a CUDA render with GPU work")
if metrics["samples"] != 129 * 97 * 32:
    raise SystemExit("Unexpected sample count")
PY
        done
    done
done

printf '\nPASS: CUDA memcheck reported zero errors for all 24 cases.\n'
