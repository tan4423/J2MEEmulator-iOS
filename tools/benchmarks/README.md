# Cycle 07 — checked shared class-data cache

Status: **integrated candidate on `jarbox-cycle07-shared-classdata`; host validated, not iOS/device validated.**

## Implementation

- `zip_classpath_loadfile_stat_checked` returns three distinct outcomes: found (0), definitive absent (1), and error (-1).
- Cache telemetry preserves hit-kind semantics: positive hit (1), negative hit (2), miss/bypass (0).
- Cache readers use an identity-checked `open(O_NOFOLLOW)` + `fstat` + `fdopen` + `mz_zip_reader_init_cfile` path.
- Both positive and negative results are checked against the admitted archive identity after reading. The JNI caller rechecks the owner after private Java-array allocation.
- Lock-busy, full reader cache, large archive/entry, and cache-admission failures use the checked direct loader. No unchecked `zip_loadfile` fallback is used by the class-data path.
- If all reader slots are occupied, class-data admission does not evict an existing reader. It falls back to checked direct I/O instead.
- The shared cache stores immutable archive bytes only. Each VM gets a newly allocated private Java byte array.
- Session telemetry reports positive hits, negative hits, and miss-or-bypass separately.

## Validation

- Full host regression after non-evicting admission: **378 tests; 362 passed, 16 skipped**.
- Targeted classpath/cache/diagnostic regression after the final telemetry label: **6 tests passed**.
- ASan + UBSan: **3 targeted tests passed**, including archive mutation during post-read identity verification, allocation failure, lock-busy fallback, negative cache semantics, and reader saturation.
- Exact-checkout product-shaped MiniJVM A/B: **120/120 measured legs**, seven build stages rc=0, all per-VM resource-owner masks 7, positive class-data calls, zero class-data fallback, actual load overlap in every multi-VM leg, and zero reader evictions with the non-evicting policy.
- The harness checks each VM's Java useful-work state digest before accepting a run. Host MiniJVM evidence only; no iOS/ARM64 or device claim.
- The separate `host_multivm_smoke plain 1` Thread.join smoke fails with the same `IllegalMonitorStateException` on this branch and on a clean worktree at the same baseline commit; treat that as a pre-existing harness/runtime issue, not a Cycle 07 regression.

## A/B evidence

- `cycle07-current-head-classdata-shared-cache-ab.json`: exact-current-source A/B before non-evicting admission. Four-VM warm distinct-path showed a severe reader-thrash regression (median wall +34.12%, about 435.5 reader evictions).
- `cycle07-current-head-no-evict-classdata-ab.json`: final A/B after non-evicting admission and complete positive/negative hit telemetry. 120 legs, zero reader evictions, zero class-data fallbacks. Peak observed shared ZIP data was about 1.54 MiB, within the existing 2 MiB budget.

Selected final results (shared relative to direct; six paired blocks per cell; negative means faster):

| VMs | State | Paths | CPU | Wall |
|---:|---|---|---:|---:|
| 1 | cold | same | -6.72% | -0.52% |
| 1 | warm | same | -18.70% | +0.12% |
| 2 | cold | same | -5.27% | +2.37% |
| 2 | warm | same | -16.90% | -3.21% |
| 2 | cold | distinct | -6.47% | -0.28% |
| 2 | warm | distinct | -6.44% | +0.68% |
| 4 | cold | same | -3.17% | -0.11% |
| 4 | warm | same | **-16.07%** | **-22.16%** |
| 4 | cold | distinct | +0.78% | +3.73% |
| 4 | warm | distinct | -6.68% | -1.36% |

Cold distinct-path 4-VM remains a small mixed case; the no-evict policy removes cache thrashing but does not guarantee a wall-time win for every workload. Do not claim universal improvement.

## Reproduction

Run from the repository root on a host with GCC, Python 3, Java, and the product boot/API JAR bundle:

```bash
export JARBOX_BUNDLE_JARS=/path/to/product/bundle/jars
export JARBOX_BENCH_OUT=/tmp/cycle07-recheck.json
python3 tools/benchmarks/run_cycle07_current_source_ab.py
```

The script copies the current checkout into a temporary build tree, uses the supplied product `minijvm_rt.jar` and `j2me_api.jar`, builds direct and shared class-data executables, and runs the paired matrix. It refuses to overwrite an existing result file.

## Promotion gate

This branch implementation has passed host correctness and performance gates. Still required before release:
1. iOS/ARM64 build with the actual Xcode toolchain.
2. Device A/B on 2/4 tabs, same-JAR and distinct-JAR controls.
3. Verify startup, gameplay, GC, memory pressure, session stop/restart, archive replacement, and network behavior.
4. Measure device CPU, wall, memory and energy. Host CPU is not iPhone energy evidence.

No version bump, IPA, or release claim is part of this change.
