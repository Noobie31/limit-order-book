# lowlat-engine

A small C++20 study in low-latency trading infrastructure:

1. **Limit order book / matching engine**: price-time priority, no heap allocation on the hot path.
2. **Market-data pipeline**: binary feed parser, lock-free SPSC queue and book update, on two pinned threads.

## Build and run

```bash
cmake -S . -B build && cmake --build build
./build/test_book                 # correctness tests (incl. cross-check vs a reference book)
./build/bench_book [num_ops]      # Project 1: flat book vs std::map baseline
./build/pipeline [num_msgs] [rate_msgs_per_sec]   # Project 2: throughput + latency
```

## Design

### Order book (`include/order_book.hpp`)
| Choice | Why |
|---|---|
| Flat array of price levels indexed by tick | O(1) level lookup, contiguous memory, no tree pointer-chasing |
| Pre-allocated order pool, id = slot index | No `new`/`malloc` and no hash map on the hot path |
| Intrusive doubly linked FIFO per level (int32 indices) | O(1) add and cancel, time priority preserved, indices are smaller than pointers |
| Cached best bid / ask | Matching starts at the top of book without searching |

`include/map_book.hpp` is the textbook version (`std::map` + `std::list` + `unordered_map`). It is used to
check correctness (random flow must give identical trades, volume and best bid/ask) and as the baseline for the speedup.

### Pipeline (`src/pipeline.cpp`, `include/spsc_queue.hpp`, `include/workload.hpp`)
- Variable-length packed binary messages, parsed with `memcpy` into fixed structs. No strings and no allocation.
- `SpscQueue`: single-producer/single-consumer ring buffer using `acquire`/`release` atomics, `head` and `tail` on separate
  cache lines (avoids false sharing), cached copies of the other side's index, and a power-of-two capacity.
- Both threads busy-spin and are pinned to separate cores: no syscalls and no scheduler wake-up latency on the hot path.
- Two modes: **unpaced** (max throughput) and **paced** (fixed message rate). Latency is measured only in paced mode,
  because at full speed the queue fills and you would be measuring queue depth instead of latency.
- Timestamps use `rdtsc`, calibrated against `steady_clock`.

## Results

> Measured on a shared 2-vCPU cloud VM (not bare metal). Re-run on your own hardware; tail latency in particular will differ.

| Metric | Result |
|---|---|
| CPU / OS | Intel Xeon @ 2.10 GHz (2 vCPU cloud VM), Ubuntu 24.04, g++ 13.3 with `-O3 -march=native` |
| `std::map` baseline | ~140-167 ns/op (~6-7M ops/sec) |
| Flat-array book | ~17-18 ns/op (~56-58M ops/sec) |
| Speedup | ~8-9x |
| Per-op latency p50 / p99 / p99.9 | 28 ns / ~110-145 ns / ~240-310 ns (includes ~10 ns rdtsc overhead) |
| Pipeline throughput | ~12-13M msgs/sec end-to-end (2 pinned threads) |
| Pipeline latency p50 at 500k msgs/sec | ~330 ns |
| Pipeline latency tail (p99) | not stable on this VM (tens of microseconds to ~1 ms between runs): hypervisor scheduling, no isolated cores |

## Honest limitations
- Synthetic order flow, not real exchange data; the wire format is custom, not real NASDAQ ITCH.
- Ids are slot indices, so the pool is sized for the run. A production book would recycle slots with a free list.
- Single instrument, limit orders only (no market, IOC, or modify orders).
- Tail latency (p99+) depends heavily on the machine. Shared or virtualized hosts show large jitter. A real setup would
  use isolated cores (`isolcpus`, `nohz_full`), disabled frequency scaling, and a real-time kernel.

## Next steps
- Free-list slot recycling and modify/replace orders.
- Parse the real NASDAQ ITCH 5.0 sample files and replay them.
- UDP multicast receiver with kernel-bypass experiments.
- `perf stat` / flamegraph analysis (cache misses, branch mispredicts) of the hot path.
