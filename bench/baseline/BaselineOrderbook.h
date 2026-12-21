#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <unordered_map>
#include <vector>

#include "Level.h"
#include "Order.h"
#include "Trade.h"

// The original node-based order book (std::map / std::list / std::unordered_map / shared_ptr), kept
// unchanged as the reference for benchmarks and differential tests.
class BaselineOrderbook
{
public:
    BaselineOrderbook() = default;
    BaselineOrderbook(const BaselineOrderbook&) = delete;
    BaselineOrderbook& operator=(const BaselineOrderbook&) = delete;

    std::optional<std::vector<Trade>> add_order(std::shared_ptr<Order> order);
    bool cancel_order(std::uint64_t order_id);
    std::size_t size() const;
    std::vector<Level> get_bids() const;
    std::vector<Level> get_asks() const;

private:
    struct OrderEntry
    {
        std::shared_ptr<Order> order;
        std::list<std::shared_ptr<Order>>::iterator location;
    };

    std::vector<Trade> match_order(Order& incoming);

    std::map<std::int32_t, std::list<std::shared_ptr<Order>>, std::greater<std::int32_t>> bids;
    std::map<std::int32_t, std::list<std::shared_ptr<Order>>, std::less<std::int32_t>> asks;
    std::unordered_map<std::uint64_t, OrderEntry> orders;
};
