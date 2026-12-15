#include <cstdio>
#include <cstdlib>
#include <memory>

#include "map_book.hpp"
#include "order_book.hpp"
#include "workload.hpp"

using namespace ll;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

static void test_rest_and_best() {
    OrderBook b(1000, 16);
    b.add(0, Side::Buy, 100, 10);
    b.add(1, Side::Buy, 101, 5);
    b.add(2, Side::Sell, 105, 7);
    CHECK(b.best_bid() == 101);
    CHECK(b.best_ask() == 105);
    CHECK(b.stats().trades == 0);
}

static void test_price_time_priority() {
    OrderBook b(1000, 16);
    b.add(0, Side::Sell, 100, 10);  // arrived first
    b.add(1, Side::Sell, 100, 10);  // arrived second
    b.add(2, Side::Buy, 100, 15);   // should fully fill #0, then 5 of #1
    CHECK(b.stats().trades == 2);
    CHECK(b.stats().volume == 15);
    CHECK(b.qty_at(Side::Sell, 100) == 5);
    CHECK(!b.cancel(0));  // #0 already filled
    CHECK(b.cancel(1));   // #1 still has 5 resting
    CHECK(b.best_ask() == -1);
}

static void test_better_price_first() {
    OrderBook b(1000, 16);
    b.add(0, Side::Sell, 102, 10);
    b.add(1, Side::Sell, 101, 10);  // better (lower) ask, arrived later
    b.add(2, Side::Buy, 102, 10);   // must hit 101 first
    CHECK(b.stats().volume == 10);
    CHECK(b.qty_at(Side::Sell, 101) == 0);
    CHECK(b.qty_at(Side::Sell, 102) == 10);
    CHECK(b.best_ask() == 102);
}

static void test_partial_fill_rests_remainder() {
    OrderBook b(1000, 16);
    b.add(0, Side::Sell, 100, 5);
    b.add(1, Side::Buy, 100, 20);
    CHECK(b.stats().volume == 5);
    CHECK(b.qty_at(Side::Buy, 100) == 15);
    CHECK(b.best_bid() == 100);
    CHECK(b.best_ask() == -1);
}

static void test_cancel_updates_best() {
    OrderBook b(1000, 16);
    b.add(0, Side::Buy, 100, 1);
    b.add(1, Side::Buy, 105, 1);
    CHECK(b.best_bid() == 105);
    CHECK(b.cancel(1));
    CHECK(b.best_bid() == 100);
    CHECK(b.cancel(0));
    CHECK(b.best_bid() == -1);
    CHECK(!b.cancel(0));  // double cancel is a no-op
}

static void test_cancel_middle_of_queue() {
    OrderBook b(1000, 16);
    b.add(0, Side::Buy, 100, 1);
    b.add(1, Side::Buy, 100, 2);
    b.add(2, Side::Buy, 100, 3);
    CHECK(b.cancel(1));
    CHECK(b.qty_at(Side::Buy, 100) == 4);
    b.add(3, Side::Sell, 100, 4);  // fills #0 (1) then #2 (3)
    CHECK(b.stats().trades == 2);
    CHECK(b.qty_at(Side::Buy, 100) == 0);
}

static void test_matches_reference_on_random_flow() {
    for (uint32_t seed : {1u, 2u, 3u, 7u, 99u}) {
        auto ops = make_ops(200'000, seed);
        auto fast = std::make_unique<OrderBook>(kMaxPrice, count_adds(ops));
        MapBook ref;
        for (const Op& o : ops) {
            if (o.type == 'A') { fast->add(o.id, o.side, o.price, o.qty); ref.add(o.id, o.side, o.price, o.qty); }
            else CHECK(fast->cancel(o.id) == ref.cancel(o.id));
            if (fast->best_bid() != ref.best_bid() || fast->best_ask() != ref.best_ask()) {
                std::printf("best bid/ask diverged (seed %u)\n", seed);
                ++failures;
                break;
            }
        }
        CHECK(fast->stats().trades == ref.stats().trades);
        CHECK(fast->stats().volume == ref.stats().volume);
    }
}

static void test_wire_roundtrip() {
    auto ops = make_ops(10'000);
    auto bytes = encode(ops);
    const uint8_t* p = bytes.data();
    for (const Op& o : ops) {
        Msg m;
        p += parse_one(p, m);
        CHECK(m.type == o.type && m.id == o.id);
        if (o.type == 'A') CHECK(m.price == o.price && m.qty == o.qty && m.side == o.side);
    }
    CHECK(p == bytes.data() + bytes.size());
}

int main() {
    test_rest_and_best();
    test_price_time_priority();
    test_better_price_first();
    test_partial_fill_rests_remainder();
    test_cancel_updates_best();
    test_cancel_middle_of_queue();
    test_matches_reference_on_random_flow();
    test_wire_roundtrip();
    if (failures == 0) std::printf("All tests passed.\n");
    return failures == 0 ? 0 : 1;
}
