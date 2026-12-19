#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <unordered_map>

#include "Order.h"

class Orderbook
{
public:
    Orderbook() = default;
    Orderbook(const Orderbook&) = delete;
    Orderbook& operator=(const Orderbook&) = delete;

    bool add_order(std::shared_ptr<Order> order);
    bool cancel_order(std::uint64_t order_id);
    std::size_t size() const;

private:
    struct OrderEntry
    {
        std::shared_ptr<Order> order;
        std::list<std::shared_ptr<Order>>::iterator location;
    };

    std::map<std::int32_t, std::list<std::shared_ptr<Order>>, std::greater<std::int32_t>> bids;
    std::map<std::int32_t, std::list<std::shared_ptr<Order>>, std::less<std::int32_t>> asks;
    std::unordered_map<std::uint64_t, OrderEntry> orders;
};
