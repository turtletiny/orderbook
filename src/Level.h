#pragma once

#include <cstdint>

struct Level
{
    std::int32_t price;
    std::uint64_t quantity;

    bool operator==(const Level&) const = default;
};
