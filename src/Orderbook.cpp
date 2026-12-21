#include "Orderbook.h"

#include <algorithm>
#include <ranges>

namespace
{
// First entry at least as good as the price; ladders run from worst to best.
auto find_price(auto& ladder, Side side, std::int32_t price)
{
    return std::ranges::partition_point(
        ladder, [side, price](const auto& entry)
        { return side == Side::Buy ? entry.price < price : entry.price > price; });
}
}

std::optional<std::vector<Trade>> Orderbook::add_order(Order order)
{
    if (order.get_quantity() == 0 || order_index.contains(order.get_order_id()))
        return std::nullopt;

    auto trades = match_order(order);
    if (order.get_quantity() > 0)
        rest_order(order);

    return trades;
}

std::vector<Trade> Orderbook::match_order(Order& incoming)
{
    std::vector<Trade> trades;
    const bool is_buy = incoming.get_side() == Side::Buy;
    const auto incoming_id = incoming.get_order_id();
    Ladder& ladder = is_buy ? asks : bids;

    while (incoming.get_quantity() > 0 && !ladder.empty())
    {
        const auto [price, level_slot] = ladder.back();
        if (is_buy ? price > incoming.get_price() : price < incoming.get_price())
            break;

        PriceLevel& level = levels[level_slot];
        while (incoming.get_quantity() > 0 && level.oldest != none)
        {
            const std::uint32_t slot = level.oldest;
            RestingOrder& resting = resting_orders[slot];
            const auto quantity = std::min(incoming.get_quantity(), resting.quantity);

            incoming.fill(quantity);
            resting.quantity -= quantity;
            level.quantity -= quantity;
            trades.push_back(Trade{.bid_order_id = is_buy ? incoming_id : resting.order_id,
                                   .ask_order_id = is_buy ? resting.order_id : incoming_id,
                                   .price = price,
                                   .quantity = quantity});

            if (resting.quantity == 0)
            {
                level.oldest = resting.next;
                if (level.oldest != none)
                    resting_orders[level.oldest].previous = none;
                order_index.take(resting.order_id);
                resting_orders.release(slot);
            }
        }

        if (level.oldest == none)
        {
            levels.release(level_slot);
            ladder.pop_back();
        }
    }

    return trades;
}

void Orderbook::rest_order(const Order& order)
{
    const std::uint32_t level_slot = find_or_create_level(order.get_side(), order.get_price());
    PriceLevel& level = levels[level_slot];

    const std::uint32_t slot = resting_orders.acquire({.order_id = order.get_order_id(),
                                                       .quantity = order.get_quantity(),
                                                       .level = level_slot,
                                                       .previous = level.newest,
                                                       .next = none});
    if (level.newest != none)
        resting_orders[level.newest].next = slot;
    else
        level.oldest = slot;

    level.newest = slot;
    level.quantity += order.get_quantity();
    order_index.insert(order.get_order_id(), slot);
}

std::uint32_t Orderbook::find_or_create_level(Side side, std::int32_t price)
{
    Ladder& ladder = side == Side::Buy ? bids : asks;
    const auto it = find_price(ladder, side, price);
    if (it != ladder.end() && it->price == price)
        return it->level;

    const std::uint32_t slot = levels.acquire(
        {.quantity = 0, .oldest = none, .newest = none, .price = price, .side = side});
    ladder.insert(it, LadderEntry{price, slot});
    return slot;
}

bool Orderbook::cancel_order(std::uint64_t order_id)
{
    const std::uint32_t slot = order_index.take(order_id);
    if (slot == OrderIndex::not_found)
        return false;

    const RestingOrder& order = resting_orders[slot];
    PriceLevel& level = levels[order.level];

    (order.previous != none ? resting_orders[order.previous].next : level.oldest) = order.next;
    (order.next != none ? resting_orders[order.next].previous : level.newest) = order.previous;
    level.quantity -= order.quantity;

    if (level.oldest == none)
    {
        Ladder& ladder = level.side == Side::Buy ? bids : asks;
        ladder.erase(find_price(ladder, level.side, level.price));
        levels.release(order.level);
    }

    resting_orders.release(slot);
    return true;
}

std::size_t Orderbook::size() const
{
    return order_index.size();
}

std::vector<Level> Orderbook::get_bids() const
{
    return summarise(bids);
}

std::vector<Level> Orderbook::get_asks() const
{
    return summarise(asks);
}

std::vector<Level> Orderbook::summarise(const Ladder& ladder) const
{
    std::vector<Level> result;
    result.reserve(ladder.size());

    for (const auto& [price, slot] : ladder | std::views::reverse)
        result.push_back(Level{price, levels[slot].quantity});

    return result;
}
