#include "Orderbook.h"

#include <iterator>

bool Orderbook::add_order(std::shared_ptr<Order> order) {
    if (!order || orders.contains(order->get_order_id()))
        return false;

    auto &level = order->get_side() == Side::Buy ? bids[order->get_price()]
                                                 : asks[order->get_price()];

    level.push_back(order);
    orders.emplace(order->get_order_id(),
                   OrderEntry{order, std::prev(level.end())});

    return true;
}

bool Orderbook::cancel_order(int order_id) {
    const auto it = orders.find(order_id);
    if (it == orders.end())
        return false;

    const auto [order, location] = it->second;
    orders.erase(it);

    const auto erase_from = [&order, &location](auto &levels) {
        const auto level = levels.find(order->get_price());
        level->second.erase(location);
        if (level->second.empty())
            levels.erase(level);
    };

    if (order->get_side() == Side::Buy)
        erase_from(bids);
    else
        erase_from(asks);

    return true;
}

std::size_t Orderbook::size() const { return orders.size(); }
