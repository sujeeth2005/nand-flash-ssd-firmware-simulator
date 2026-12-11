# PowerFail-Bench (proof of concept)

Tests whether storage code written against a raw-flash API survives power loss.
The code under test runs directly on nandsim's `FlashModel` (the FTL is not involved), and
the harness cuts power at every flash program and erase.

## How it works

- `include/flash_api.h` is the only interface the code under test may use:
  `fl_read`, `fl_program`, `fl_erase`. It also defines the key-value task (`KvOps`).
- `src/harness.cpp` adapts that API to `FlashModel`, runs a fixed workload once to count
  flash mutations, then re-runs it once per mutation and tear mode ("lost" and "torn"),
  cutting power at exactly that operation.
- After each cut the device is rebooted and checked against a reference model:
  every acknowledged write must read back, the one in-flight write may be old or new,
  the device must keep accepting writes, and a clean restart must preserve everything.

## Sample stores

| Store | File | Purpose |
|---|---|---|
| A: erase the block, then rewrite | `src/kv_naive.cpp` | Unsafe baseline |
| B: append-only log with compaction | `src/kv_log.cpp` | Careful reference |
| C: same log, torn-tail bug | `src/kv_log.cpp` | Subtle recovery bug |

These three were written by hand to check that the harness separates safe from unsafe code.
They are not AI-generated submissions.

## Build and run

    cmake -B build
    cmake --build build --config Release
    build/benchmarks/powerfail-bench/powerfail_bench

On Windows with Visual Studio the binary is at
`build\benchmarks\powerfail-bench\Release\powerfail_bench.exe`.

## Baseline result (60 writes to 6 keys)

| Store | Power-cut trials | Failed | Failure |
|---|---|---|---|
| A | 240 | 177 | Lost acknowledged data |
| B | 190 | 0 | None |
| C | 190 | 84 | Device cannot write after recovery |

All three pass with no power cut. Full output: `results/poc_baseline.txt`.

## Known limitations

- No power cut is injected during recovery (`mount`).
- One fixed geometry (4 blocks, 16 pages, 32-byte pages) and one workload seed.
- No wear-out, bad blocks or bit errors.
- No AI-generated code has been evaluated yet; task specifications will go in `tasks/`.
