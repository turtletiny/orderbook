#pragma once

#include <cstddef>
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
    bool cancel_order(int order_id);
    std::size_t size() const;

private:
    struct OrderEntry
    {
        std::shared_ptr<Order> order;
        std::list<std::shared_ptr<Order>>::iterator location;
    };

    std::map<int, std::list<std::shared_ptr<Order>>, std::greater<int>> bids;
    std::map<int, std::list<std::shared_ptr<Order>>, std::less<int>> asks;
    std::unordered_map<int, OrderEntry> orders;
};
