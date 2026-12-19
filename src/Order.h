#pragma once

#include <cstdint>
#include <stdexcept>

#include "Side.h"

class Order
{
public:
    Order(std::uint64_t order_id, Side side, std::int32_t price, std::uint32_t quantity)
        : order_id{order_id}, side{side}, price{price}, quantity{quantity}
    {
    }

    std::uint64_t get_order_id() const { return order_id; }
    Side get_side() const { return side; }
    std::int32_t get_price() const { return price; }
    std::uint32_t get_quantity() const { return quantity; }

    void fill(std::uint32_t fill_quantity)
    {
        if (fill_quantity > quantity)
            throw std::logic_error("Order cannot be filled for more than its remaining quantity");

        quantity -= fill_quantity;
    }

private:
    std::uint64_t order_id;
    Side side;
    std::int32_t price;
    std::uint32_t quantity;
};
