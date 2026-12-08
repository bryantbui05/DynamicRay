#!/bin/bash
#SBATCH -J dynamicray-tsan
#SBATCH -A TRA25006
#SBATCH -p vm-small
#SBATCH -N 1
#SBATCH -n 1
#SBATCH --cpus-per-task=8
#SBATCH -t 00:20:00
#SBATCH -o dynamicray-tsan-%j.log

# Submit from the DynamicRay root. The job inherits the loaded modules.
# The queue test uses g++ by default. The OpenMP tests use Clang and Archer.
# Set TSAN_QUEUE_CXX, TSAN_CXX, or TSAN_ARCHER if the tools are in custom locations.
# Submit dynamicray_memcheck_ls6.slurm separately for the report's CUDA memcheck.
set -euo pipefail

project_dir="${SLURM_SUBMIT_DIR:?Submit from the DynamicRay project root}"
job_dir="${SCRATCH:?TACC SCRATCH is not set}/dynamicray-tsan-${SLURM_JOB_ID:?Missing Slurm job ID}"
mkdir -p "$job_dir"
run_dir="$(mktemp -d "$job_dir/run.XXXXXX")"
mkdir "$run_dir/source"

finish() {
    local status=$?
    local logs=()
    shopt -s nullglob
    logs=("$run_dir"/tsan.*)
    if (( ${#logs[@]} > 0 )); then
        printf '\nThreadSanitizer diagnostics:\n'
        cat -- "${logs[@]}"
        if grep -Eq 'WARNING: ThreadSanitizer:|FATAL: ThreadSanitizer:|ERROR: ThreadSanitizer:' "${logs[@]}"; then
            status=66
        fi
    fi
    case "$status" in
        0) printf '\nPASS: Queue and OpenMP scheduler checks completed.\n' ;;
        77) printf '\nPARTIAL: Queue check completed. OpenMP checks were skipped.\n' ;;
        *) printf '\nFAILED: ThreadSanitizer job exited with status %s.\n' "$status" ;;
    esac
    printf 'Scratch results: %s\n' "$run_dir"
    exit "$status"
}
trap finish EXIT

if [[ ! -f "$project_dir/Makefile" || ! -f "$project_dir/tests/queue_tests.cpp" ]]; then
    printf 'Submit from the directory containing the DynamicRay Makefile and tests.\n' >&2
    exit 1
fi

{
    printf 'Job: %s\nNode: %s\n' "$SLURM_JOB_ID" "$(hostname)"
    date -Is
    uname -srmo
    if command -v module >/dev/null 2>&1; then module list; fi
    if command -v git >/dev/null 2>&1; then
        git -C "$project_dir" rev-parse HEAD || true
    fi
} 2>&1 | tee "$run_dir/environment.txt"

cp -a "$project_dir/Makefile" "$project_dir/src" "$project_dir/scripts" \
    "$project_dir/tests" "$run_dir/source/"
cd "$run_dir/source"

flags="-O1 -g -std=c++17 -fopenmp -ffp-contract=off -fsanitize=thread -fno-omit-frame-pointer"
export TSAN_OPTIONS="halt_on_error=1:exitcode=66:log_path=$run_dir/tsan"
export OMP_NUM_THREADS=4
export OMP_DYNAMIC=FALSE

queue_cxx="${TSAN_QUEUE_CXX:-g++}"
command -v "$queue_cxx" >/dev/null || { printf 'Load GCC or set TSAN_QUEUE_CXX.\n' >&2; exit 1; }
"$queue_cxx" --version | tee -a "$run_dir/environment.txt"
make CXX="$queue_cxx" CXXFLAGS="$flags" build/queue_tests
printf '\nTesting concurrent queue ownership, cancellation, and deadline admission.\n'
./build/queue_tests 2>&1 | tee "$run_dir/queue-tests.log"

clang_cxx="${TSAN_CXX:-clang++}"
if ! command -v "$clang_cxx" >/dev/null; then
    printf 'Clang is unavailable. Load it or set TSAN_CXX before submitting.\n' >&2
    exit 77
fi
archer="${TSAN_ARCHER:-$("$clang_cxx" -print-file-name=libarcher.so)}"
if [[ "$archer" == libarcher.so ]]; then
    archer="$("$clang_cxx" -print-resource-dir)/../../libarcher.so"
fi
if [[ ! -r "$archer" ]]; then
    printf 'Archer was not found. Set TSAN_ARCHER to the OpenMP runtime’s libarcher.so.\n' >&2
    exit 77
fi
if ! python3 -c 'import numpy'; then
    printf 'Python with NumPy is required for the OpenMP scheduler integration test.\n' >&2
    exit 77
fi

"$clang_cxx" --version | tee -a "$run_dir/environment.txt"
printf 'Archer: %s\n' "$archer" | tee -a "$run_dir/environment.txt"
export OMP_TOOL=enabled
export OMP_TOOL_LIBRARIES="$archer"
export TSAN_OPTIONS="$TSAN_OPTIONS:ignore_noninstrumented_modules=1"
make CXX="$clang_cxx" CXXFLAGS="$flags" build/scheduler_test
printf '\nTesting scene 2 at 129 x 97 and 19 spp with four OpenMP workers and the CPU mock.\n'
python3 tests/scheduler_integration.py build/scheduler_test 2>&1 | tee "$run_dir/scheduler-tests.log"
