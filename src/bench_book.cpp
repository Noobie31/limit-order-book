// Project 1 benchmark: flat-array OrderBook vs. std::map baseline on identical order flow.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "map_book.hpp"
#include "order_book.hpp"
#include "timing.hpp"
#include "workload.hpp"

using namespace ll;

template <class Book, class MakeBook>
static double run_once(MakeBook make, const std::vector<Op>& ops, TradeStats& out_stats,
                       int64_t& bb, int64_t& ba) {
    auto book = make();  // construction (allocation) is NOT timed
    uint64_t t0 = steady_ns();
    for (const Op& o : ops) {
        if (o.type == 'A') book->add(o.id, o.side, o.price, o.qty);
        else book->cancel(o.id);
    }
    uint64_t t1 = steady_ns();
    out_stats = book->stats();
    bb = book->best_bid();
    ba = book->best_ask();
    return double(t1 - t0);
}

int main(int argc, char** argv) {
    size_t n = argc > 1 ? size_t(std::atoll(argv[1])) : 2'000'000;
    const int reps = 5;
    auto ops = make_ops(n);
    uint32_t max_orders = count_adds(ops);

    std::printf("Order flow: %zu ops (%u adds), best of %d runs\n\n", n, max_orders, reps);

    TradeStats s_fast{}, s_map{};
    int64_t fb = 0, fa = 0, mb = 0, ma = 0;
    double best_fast = 1e30, best_map = 1e30;
    for (int r = 0; r < reps; ++r) {
        best_fast = std::min(best_fast, run_once<OrderBook>(
            [&] { return std::make_unique<OrderBook>(kMaxPrice, max_orders); }, ops, s_fast, fb, fa));
        best_map = std::min(best_map, run_once<MapBook>(
            [&] { return std::make_unique<MapBook>(); }, ops, s_map, mb, ma));
    }

    bool same = s_fast.trades == s_map.trades && s_fast.volume == s_map.volume && fb == mb && fa == ma;
    std::printf("Correctness cross-check (trades, volume, best bid/ask): %s\n", same ? "MATCH" : "MISMATCH");
    std::printf("  trades=%llu volume=%llu best_bid=%lld best_ask=%lld\n\n",
                (unsigned long long)s_fast.trades, (unsigned long long)s_fast.volume,
                (long long)fb, (long long)fa);
    if (!same) return 1;

    auto report = [&](const char* name, double ns) {
        std::printf("%-22s %8.1f ns/op   %7.2f M ops/sec\n", name, ns / double(n), double(n) / ns * 1e3);
    };
    report("std::map baseline", best_map);
    report("flat-array + pool", best_fast);
    std::printf("Speedup: %.1fx\n\n", best_map / best_fast);

    // Per-operation latency distribution for the fast book (rdtsc around every op).
    auto book = std::make_unique<OrderBook>(kMaxPrice, max_orders);
    std::vector<uint32_t> lat;
    lat.reserve(n);
    for (const Op& o : ops) {
        uint64_t a = now_ticks();
        if (o.type == 'A') book->add(o.id, o.side, o.price, o.qty);
        else book->cancel(o.id);
        lat.push_back(uint32_t(now_ticks() - a));
    }
    auto p = percentiles_ns(lat);
    std::printf("Per-op latency (flat book, includes ~10 ns rdtsc overhead):\n");
    std::printf("  p50=%.0f ns  p99=%.0f ns  p99.9=%.0f ns  max=%.0f ns\n", p.p50, p.p99, p.p999, p.max);
    return 0;
}
