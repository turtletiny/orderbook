#pragma once

#include <cstdint>

struct Trade
{
    std::uint64_t bid_order_id;
    std::uint64_t ask_order_id;
    std::int32_t price;
    std::uint32_t quantity;

    bool operator==(const Trade&) const = default;
};
