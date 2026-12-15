#pragma once
// Deterministic synthetic order flow used by the tests and the benchmark.
#include <cstdint>
#include <random>
#include <vector>

#include "order_book.hpp"

namespace ll {

constexpr uint32_t kMaxPrice = 10000;  // price ticks
constexpr uint32_t kMid = 5000;

struct Op {
    uint8_t type;  // 'A' add, 'C' cancel
    Side side;
    uint32_t id, price, qty;
};

// ~70% adds, ~30% cancels. Buys cluster just below mid, sells just above, with some overlap
// so a share of orders cross the spread and actually trade.
inline std::vector<Op> make_ops(size_t n, uint32_t seed = 42) {
    std::mt19937 rng(seed);
    std::vector<Op> ops;
    ops.reserve(n);
    std::vector<uint32_t> live;
    uint32_t next_id = 0;
    for (size_t i = 0; i < n; ++i) {
        if (!live.empty() && rng() % 100 < 30) {
            size_t k = rng() % live.size();
            ops.push_back({'C', Side::Buy, live[k], 0, 0});
            live[k] = live.back();
            live.pop_back();
        } else {
            Side s = (rng() & 1) ? Side::Buy : Side::Sell;
            int off = int(rng() % 36) - 30;  // -30 .. +5
            uint32_t p = s == Side::Buy ? kMid + off : kMid - off;
            ops.push_back({'A', s, next_id, p, uint32_t(1 + rng() % 100)});
            live.push_back(next_id++);
        }
    }
    return ops;
}

inline uint32_t count_adds(const std::vector<Op>& ops) {
    uint32_t n = 0;
    for (auto& o : ops) n += (o.type == 'A');
    return n;
}

}  // namespace ll
