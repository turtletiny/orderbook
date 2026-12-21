#include "BaselineOrderbook.h"

#include <algorithm>
#include <iterator>

namespace
{
std::vector<Level> summarise(const auto& side)
{
    std::vector<Level> result;
    result.reserve(side.size());

    for (const auto& [price, resting_orders] : side)
    {
        std::uint64_t quantity = 0;
        for (const auto& order : resting_orders)
            quantity += order->get_quantity();

        result.push_back(Level{price, quantity});
    }

    return result;
}
}

std::optional<std::vector<Trade>> BaselineOrderbook::add_order(std::shared_ptr<Order> order)
{
    if (!order || order->get_quantity() == 0 || orders.contains(order->get_order_id()))
        return std::nullopt;

    auto trades = match_order(*order);
    if (order->get_quantity() == 0)
        return trades;

    auto& level =
        order->get_side() == Side::Buy ? bids[order->get_price()] : asks[order->get_price()];

    level.push_back(order);
    orders.emplace(order->get_order_id(), OrderEntry{order, std::prev(level.end())});

    return trades;
}

std::vector<Trade> BaselineOrderbook::match_order(Order& incoming)
{
    std::vector<Trade> trades;
    const bool is_buy = incoming.get_side() == Side::Buy;

    const auto match_against = [&](auto& levels)
    {
        while (incoming.get_quantity() > 0 && !levels.empty())
        {
            const auto level = levels.begin();
            auto& [price, resting_orders] = *level;

            if (is_buy ? price > incoming.get_price() : price < incoming.get_price())
                break;

            Order& resting = *resting_orders.front();
            const auto quantity = std::min(incoming.get_quantity(), resting.get_quantity());
            const auto incoming_id = incoming.get_order_id();
            const auto resting_id = resting.get_order_id();

            incoming.fill(quantity);
            resting.fill(quantity);
            trades.push_back(Trade{.bid_order_id = is_buy ? incoming_id : resting_id,
                                   .ask_order_id = is_buy ? resting_id : incoming_id,
                                   .price = price,
                                   .quantity = quantity});

            if (resting.get_quantity() == 0)
            {
                orders.erase(resting_id);
                resting_orders.pop_front();
                if (resting_orders.empty())
                    levels.erase(level);
            }
        }
    };

    if (is_buy)
        match_against(asks);
    else
        match_against(bids);

    return trades;
}

bool BaselineOrderbook::cancel_order(std::uint64_t order_id)
{
    const auto it = orders.find(order_id);
    if (it == orders.end())
        return false;

    const auto [order, location] = it->second;
    orders.erase(it);

    const auto erase_from = [&order, &location](auto& levels)
    {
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

std::size_t BaselineOrderbook::size() const
{
    return orders.size();
}

std::vector<Level> BaselineOrderbook::get_bids() const
{
    return summarise(bids);
}

std::vector<Level> BaselineOrderbook::get_asks() const
{
    return summarise(asks);
}
