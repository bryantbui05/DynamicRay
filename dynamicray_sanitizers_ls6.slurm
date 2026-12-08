#!/bin/bash
#SBATCH -J dynamicray-sanitizers
#SBATCH -A TRA25006
#SBATCH -p gpu-a100-small
#SBATCH -N 1
#SBATCH -n 1
#SBATCH --cpus-per-task=8
#SBATCH -t 01:20:00
#SBATCH -o dynamicray-sanitizers-%j.log

# Submit this wrapper from the DynamicRay root with both child scripts present.
# Bash runs both stages within this job's A100 allocation.
set -euo pipefail

project_dir="${SLURM_SUBMIT_DIR:?Submit from the DynamicRay project root}"
tsan_script="$project_dir/dynamicray_tsan_ls6.slurm"
memcheck_script="$project_dir/dynamicray_memcheck_ls6.slurm"

for script in "$tsan_script" "$memcheck_script"; do
    if [[ ! -r "$script" ]]; then
        printf 'Missing job stage: %s\n' "$script" >&2
        exit 1
    fi
done

tsan_status=0
memcheck_status=0

printf '\n===== CPU ThreadSanitizer =====\n'
(
    if command -v module >/dev/null; then module load gcc || exit "$?"; fi
    exec bash "$tsan_script"
) || tsan_status=$?

printf '\n===== CUDA Compute Sanitizer memcheck =====\n'
bash "$memcheck_script" || memcheck_status=$?

printf '\nThreadSanitizer exit code: %s\n' "$tsan_status"
printf 'CUDA memcheck exit code: %s\n' "$memcheck_status"
if (( tsan_status == 77 )); then
    printf 'ThreadSanitizer completed the queue check and skipped the OpenMP checks.\n'
fi
if (( memcheck_status != 0 )); then
    exit "$memcheck_status"
fi
exit "$tsan_status"
