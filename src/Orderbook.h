#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include "Level.h"
#include "Order.h"
#include "OrderIndex.h"
#include "Pool.h"
#include "Trade.h"

// Price-time priority limit order book on contiguous storage:
//   - each side is a sorted array of prices with the best price at the back, so activity near the
//     top of the book shifts few elements;
//   - each price level is a FIFO queue of orders linked by 32-bit pool index;
//   - orders and levels live in pools, so a warmed-up book does not allocate to rest or cancel.
class Orderbook
{
public:
    Orderbook() = default;
    Orderbook(const Orderbook&) = delete;
    Orderbook& operator=(const Orderbook&) = delete;

    // Returns the resulting trades, or nullopt if the order has no quantity or a duplicate id.
    std::optional<std::vector<Trade>> add_order(Order order);
    bool cancel_order(std::uint64_t order_id);
    std::size_t size() const;
    std::vector<Level> get_bids() const;
    std::vector<Level> get_asks() const;

private:
    static constexpr std::uint32_t none = std::numeric_limits<std::uint32_t>::max();

    struct RestingOrder
    {
        std::uint64_t order_id;
        std::uint32_t quantity;
        std::uint32_t level;
        std::uint32_t previous;
        std::uint32_t next;
    };

    struct PriceLevel
    {
        std::uint64_t quantity;
        std::uint32_t oldest;
        std::uint32_t newest;
        std::int32_t price;
        Side side;
    };

    struct LadderEntry
    {
        std::int32_t price;
        std::uint32_t level;
    };

    using Ladder = std::vector<LadderEntry>;

    std::vector<Trade> match_order(Order& incoming);
    void rest_order(const Order& order);
    std::uint32_t find_or_create_level(Side side, std::int32_t price);
    std::vector<Level> summarise(const Ladder& ladder) const;

    Ladder bids; // ascending price
    Ladder asks; // descending price
    Pool<PriceLevel> levels;
    Pool<RestingOrder> resting_orders;
    OrderIndex order_index;
};
