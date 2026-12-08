#!/bin/bash
#SBATCH -J dynamicray-ncu
#SBATCH -A TRA25006
#SBATCH -p gpu-a100-small
#SBATCH -N 1
#SBATCH -n 1
#SBATCH --cpus-per-task=4
#SBATCH -t 00:30:00
#SBATCH -o dynamicray-ncu-%j.log

# Submit from the DynamicRay project root. CUDA_MODULE can override cuda/12.8.
set -euo pipefail

project_dir="${SLURM_SUBMIT_DIR:?Submit from the DynamicRay project root}"
job_dir="${SCRATCH:?TACC SCRATCH is not set}/dynamicray-ncu-${SLURM_JOB_ID:?Missing Slurm job ID}"
mkdir -p "$job_dir"
run_dir="$(mktemp -d "$job_dir/run.XXXXXX")"
mkdir "$run_dir/source"

finish() {
    local status=$?
    if (( status != 0 )); then
        printf '\nFAILED: Nsight Compute job exited with status %s.\n' "$status" >&2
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
for tool in cmake nvcc ncu nvidia-smi; do
    if ! command -v "$tool" >/dev/null; then
        printf 'Missing %s. Load the appropriate Lonestar6 module and resubmit.\n' "$tool" >&2
        exit 1
    fi
done

width=640
height=360
spp=32
pilot=4
tile=16
batch=128
seed=42
bounces=5
tiles=$(( ((width + tile - 1) / tile) * ((height + tile - 1) / tile) ))
pilot_launches=$(( (tiles + batch - 1) / batch ))

{
    printf 'Job: %s\nNode: %s\n' "$SLURM_JOB_ID" "$(hostname)"
    date -Is
    module list
    if command -v git >/dev/null; then git -C "$project_dir" rev-parse HEAD || true; fi
    nvidia-smi --query-gpu=name,uuid,driver_version --format=csv
    nvcc --version
    ncu --version
    printf 'Input: scenes 2 and 3, %sx%s, %s spp, %s pilot spp, %s bounces, seed %s\n' \
        "$width" "$height" "$spp" "$pilot" "$bounces" "$seed"
    printf 'Adaptive GPU-only, %s-pixel tiles, %s tiles per batch, skip %s pilot launches\n' \
        "$tile" "$batch" "$pilot_launches"
} 2>&1 | tee "$run_dir/environment.txt"

cp -a "$project_dir/CMakeLists.txt" "$project_dir/src" "$project_dir/assets" "$run_dir/source/"
cd "$run_dir/source"
cmake -S . -B "$run_dir/build" \
    -DDR_BACKEND=CUDA -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_CUDA_COMPILER="$(command -v nvcc)" \
    -DCMAKE_CUDA_ARCHITECTURES=80 -DCMAKE_CUDA_FLAGS=-lineinfo
cmake --build "$run_dir/build" --parallel "${SLURM_CPUS_PER_TASK:-4}"

exe="$run_dir/build/dynamicray"
"$exe" --list-devices | tee -a "$run_dir/environment.txt"

sections=(
    --section LaunchStats
    --section SpeedOfLight
    --section Occupancy
    --section MemoryWorkloadAnalysis
    --section SchedulerStats
    --section WarpStateStats
    --section SourceCounters
)

for scene in 2 3; do
    profile="$run_dir/scene-$scene-production.ncu-rep"
    printf '\nProfiling the first production CUDA launch for scene %s.\n' "$scene"
    ncu "${sections[@]}" --kernel-name-base demangled --rename-kernels off \
        --kernel-name 'regex:dr::kernel\(' --launch-skip "$pilot_launches" --launch-count 1 \
        --replay-mode kernel --clock-control none --import-source yes --export "$profile" \
        "$exe" --device 0 --scene "$scene" --mode gpu --sampling adaptive \
        --width "$width" --height "$height" --spp "$spp" --pilot "$pilot" --bounces "$bounces" \
        --threads 4 --seed "$seed" --tile "$tile" --batch "$batch" --output "$run_dir/scene-$scene-render" \
        2>&1 | tee "$run_dir/scene-$scene-profile.log"
    if [[ ! -s "$profile" ]]; then
        printf 'No Nsight Compute report for scene %s. See the profile log.\n' "$scene" >&2
        exit 1
    fi
    ncu --import "$profile" --page details --print-details all > "$run_dir/scene-$scene-details.txt"
    ncu --import "$profile" --page raw --csv > "$run_dir/scene-$scene-metrics.csv"
done

printf '\nPASS: Saved two production-kernel profiles, details, and raw metric CSVs.\n'
