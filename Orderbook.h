#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <unordered_map>

#include "Order.h"
#include "Usings.h"

class Orderbook
{
public:
    Orderbook() = default;
    Orderbook(const Orderbook&) = delete;
    Orderbook& operator=(const Orderbook&) = delete;

    bool AddOrder(OrderPointer order);
    bool CancelOrder(OrderId orderId);
    std::size_t Size() const;

private:
    struct OrderEntry
    {
        OrderPointer order_;
        OrderPointers::iterator location_;
    };

    std::map<Price, OrderPointers, std::greater<Price>> bids_;
    std::map<Price, OrderPointers, std::less<Price>> asks_;
    std::unordered_map<OrderId, OrderEntry> orders_;
};
