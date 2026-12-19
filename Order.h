#pragma once

#include "Side.h"

class Order
{
public:
    Order(int order_id, Side side, int price, int quantity)
        : order_id{ order_id }
        , side{ side }
        , price{ price }
        , quantity{ quantity }
    { }

    int get_order_id() const { return order_id; }
    Side get_side() const { return side; }
    int get_price() const { return price; }
    int get_quantity() const { return quantity; }

private:
    int order_id;
    Side side;
    int price;
    int quantity;
};
