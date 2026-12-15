#pragma once
// Baseline order book written the "textbook" way: std::map of price -> std::list of orders,
// plus an unordered_map for cancels. Same behavior as OrderBook, used to (1) cross-check
// correctness and (2) show how much the flat-array design buys you.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <unordered_map>

#include "order_book.hpp"

namespace ll {

class MapBook {
public:
    void add(uint32_t id, Side side, uint32_t price, uint32_t qty) {
        if (side == Side::Buy) {
            qty = sweep(asks_, price, qty, true);
            if (qty > 0) rest(bids_, id, side, price, qty);
        } else {
            qty = sweep(bids_, price, qty, false);
            if (qty > 0) rest(asks_, id, side, price, qty);
        }
    }

    bool cancel(uint32_t id) {
        auto it = loc_.find(id);
        if (it == loc_.end()) return false;
        Loc l = it->second;
        loc_.erase(it);
        if (l.side == Side::Buy) erase_from(bids_, l);
        else erase_from(asks_, l);
        return true;
    }

    int64_t best_bid() const { return bids_.empty() ? -1 : int64_t(bids_.begin()->first); }
    int64_t best_ask() const { return asks_.empty() ? -1 : int64_t(asks_.begin()->first); }
    const TradeStats& stats() const { return stats_; }

private:
    struct Ord { uint32_t id, qty; };
    using Queue = std::list<Ord>;
    struct Loc { Side side; uint32_t price; Queue::iterator it; };

    template <class Book>
    uint32_t sweep(Book& opp, uint32_t price, uint32_t qty, bool is_buy) {
        while (qty > 0 && !opp.empty()) {
            auto lvl = opp.begin();
            if (is_buy ? price < lvl->first : price > lvl->first) break;
            Queue& q = lvl->second;
            while (qty > 0 && !q.empty()) {
                Ord& o = q.front();
                uint32_t fill = std::min(qty, o.qty);
                o.qty -= fill;
                qty -= fill;
                ++stats_.trades;
                stats_.volume += fill;
                if (o.qty == 0) {
                    loc_.erase(o.id);
                    q.pop_front();
                }
            }
            if (q.empty()) opp.erase(lvl);
        }
        return qty;
    }

    template <class Book>
    void rest(Book& book, uint32_t id, Side side, uint32_t price, uint32_t qty) {
        Queue& q = book[price];
        q.push_back({id, qty});
        loc_[id] = {side, price, std::prev(q.end())};
    }

    template <class Book>
    void erase_from(Book& book, const Loc& l) {
        auto lvl = book.find(l.price);
        lvl->second.erase(l.it);
        if (lvl->second.empty()) book.erase(lvl);
    }

    std::map<uint32_t, Queue, std::greater<uint32_t>> bids_;
    std::map<uint32_t, Queue> asks_;
    std::unordered_map<uint32_t, Loc> loc_;
    TradeStats stats_;
};

}  // namespace ll
