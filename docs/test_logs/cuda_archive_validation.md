# Version 2 validation

The v1 CPU performance records and example renders are historical artifacts.
They are retained under `examples/` and documented in `VALIDATION_V1.md`.
They must not be presented as measurements of the new scheduler.

The user has run v1 on an LS6 GPU node; their graph showed that hybrid could lose
to GPU-only, especially uniform Occlusion. V2 addresses its repeated tile
transfers, batch rendezvous, and unstable per-batch CPU-fraction adaptation.

## Validation available locally

- C++17/OpenMP compiler checks with warning flags.
- Geometry, RNG, prefix-sample budget, and finite-radiance tests.
- CPU integration tests for all scenes, partial tiles, exact budgets, deterministic
  output across worker counts, and invalid arguments.
- Queue cancellation, deadline admission, and concurrent exactly-once ownership
  stress test (the production queue implementation, not a separate imitation).
- All four modes and both policies using a clearly marked CPU mock GPU backend.
- Repeated concurrent hybrid/fixed image and allocation equivalence against CPU.
- Fixed fraction endpoints, tiny-work GPU-only fallback, and injected backend
  exception propagation/cancellation without a hang.

AddressSanitizer/UndefinedBehaviorSanitizer also passed the concurrent integration
suite with leak detection disabled (the host cannot run LeakSanitizer reliably).
This is not a ThreadSanitizer run or proof of absence of all concurrency defects.

A cross-version CPU check on all three scenes at 83x57 / 31 total spp found
identical per-pixel production allocations and relative RMS image differences
between 8.98e-8 and 1.19e-6, consistent with changed float accumulation grouping.
The tuning/benchmark/plot pipeline passed a small smoke test using the CPU mock;
its timings are deliberately not distributed as GPU performance evidence.

The final checked results and any sanitizer findings are recorded in `test_logs/`.
One indentation warning in the test code was corrected; the clean queue rebuild
is recorded separately in `v2_queue_rebuild.txt`.
Mock timing is not a GPU speed measurement. Never use it to claim a project win.

## Required on LS6

1. Rebuild the changed C++ and CUDA sources using the already working modules.
2. Run `validate_gpu.py` against the real CUDA executable.
3. Run `benchmark.py` at identical scene, sample, resolution and core budgets.
4. Inspect render time, CPU tail time, actual CPU fraction, and transfer bytes.
5. Optionally tune GPU-only and hybrid batch sizes independently using `tune.py`,
   freeze the configuration, and repeat the benchmark.

No A100 is available in the authoring environment. New CUDA compilation, real
GPU numerical equivalence, and the >=25%/5% targets remain unverified here.
The performance goal is an empirical requirement, not something a code change
can truthfully certify without running on the target hardware.
