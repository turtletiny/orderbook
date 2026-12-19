#include "Orderbook.h"

#include <iterator>

bool Orderbook::AddOrder(OrderPointer order)
{
    if (!order || orders_.contains(order->GetOrderId()))
        return false;

    auto& level = order->GetSide() == Side::Buy
        ? bids_[order->GetPrice()]
        : asks_[order->GetPrice()];

    level.push_back(order);
    orders_.emplace(order->GetOrderId(), OrderEntry{ order, std::prev(level.end()) });

    return true;
}

bool Orderbook::CancelOrder(OrderId orderId)
{
    const auto it = orders_.find(orderId);
    if (it == orders_.end())
        return false;

    const auto [order, location] = it->second;
    orders_.erase(it);

    const auto eraseFrom = [&order, &location](auto& levels)
    {
        const auto level = levels.find(order->GetPrice());
        level->second.erase(location);
        if (level->second.empty())
            levels.erase(level);
    };

    if (order->GetSide() == Side::Buy)
        eraseFrom(bids_);
    else
        eraseFrom(asks_);

    return true;
}

std::size_t Orderbook::Size() const
{
    return orders_.size();
}
