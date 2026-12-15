# limit-order-book

A C++20 limit order book and matching engine with price-time priority and no heap allocation on the hot path.
It is benchmarked against a textbook `std::map` implementation that doubles as a correctness reference.

Companion project: [market-data-pipeline](https://github.com/Noobie31/market-data-pipeline) feeds a binary
message stream into this book through a lock-free queue.

## Build and run

```bash
cmake -S . -B build && cmake --build build
./build/test_book              # unit tests + randomized cross-check against the std::map reference
./build/bench_book [num_ops]   # flat book vs std::map baseline
```

## Design

| Choice | Why |
|---|---|
| Flat array of price levels indexed by tick | O(1) level lookup, contiguous memory, no tree pointer-chasing |
| Pre-allocated order pool, id = slot index | No `new`/`malloc` and no hash map on the hot path |
| Intrusive doubly linked FIFO per level (int32 indices) | O(1) add and cancel, time priority preserved, indices are smaller than pointers |
| Cached best bid / ask | Matching starts at the top of book without searching |

- `include/order_book.hpp`: the fast book (add, cancel, match, best bid/ask).
- `include/map_book.hpp`: the textbook version (`std::map` + `std::list` + `unordered_map`). Random order flow must
  produce identical trades, volume and best bid/ask in both books; that is the main correctness test.
- `include/workload.hpp`: deterministic synthetic order flow (about 70% adds, 30% cancels, with some crossing orders).
- `include/timing.hpp`: `rdtsc` timestamps calibrated against `steady_clock`, and percentile helpers.

## Results

> Measured on a shared 2-vCPU cloud VM (not bare metal). Re-run on your own hardware; tail latency in particular will differ.

| Metric | Result |
|---|---|
| CPU / OS | Intel Xeon @ 2.10 GHz (2 vCPU cloud VM), Ubuntu 24.04, g++ 13.3 with `-O3 -march=native` |
| `std::map` baseline | ~139-167 ns/op (~6-7M ops/sec) |
| Flat-array book | ~17-18 ns/op (~55-58M ops/sec) |
| Speedup | ~8x (7.6x-9.3x across runs) |
| Per-op latency p50 / p99 / p99.9 | 28 ns / ~110-145 ns / ~240-310 ns (includes ~10 ns rdtsc overhead) |

## Honest limitations
- Synthetic order flow, not real exchange data.
- Ids are slot indices, so the pool is sized for the run. A production book would recycle slots with a free list.
- Single instrument, limit orders only (no market, IOC, or modify orders).

## Next steps
- Free-list slot recycling and modify/replace orders.
- Replay real NASDAQ ITCH 5.0 sample data.
- `perf stat` / flamegraph analysis (cache misses, branch mispredicts) of the hot path.
