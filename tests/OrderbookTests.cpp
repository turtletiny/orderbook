#include <cstdint>
#include <iostream>
#include <memory>
#include <source_location>
#include <vector>

#include "Orderbook.h"

int failures = 0;

void check(bool condition, std::source_location location = std::source_location::current())
{
    if (condition)
        return;

    ++failures;
    std::cerr << location.function_name() << " failed at line " << location.line() << '\n';
}

auto add(Orderbook& orderbook, std::uint64_t order_id, Side side, std::int32_t price,
         std::uint32_t quantity)
{
    return orderbook.add_order(std::make_shared<Order>(order_id, side, price, quantity));
}

void test_orders_rest_when_prices_do_not_cross()
{
    Orderbook orderbook;
    check(add(orderbook, 1, Side::Buy, 99, 10)->empty());
    check(add(orderbook, 2, Side::Buy, 100, 5)->empty());
    check(add(orderbook, 3, Side::Sell, 102, 8)->empty());
    check(add(orderbook, 4, Side::Sell, 101, 4)->empty());
    check(orderbook.get_bids() == std::vector<Level>{{100, 5}, {99, 10}});
    check(orderbook.get_asks() == std::vector<Level>{{101, 4}, {102, 8}});
}

void test_full_match_empties_book()
{
    Orderbook orderbook;
    add(orderbook, 1, Side::Sell, 100, 10);
    check(add(orderbook, 2, Side::Buy, 100, 10) == std::vector<Trade>{{2, 1, 100, 10}});
    check(orderbook.size() == 0);
    check(orderbook.get_bids().empty());
    check(orderbook.get_asks().empty());
}

void test_partial_fill_leaves_remainder()
{
    Orderbook orderbook;
    add(orderbook, 1, Side::Buy, 100, 10);
    check(add(orderbook, 2, Side::Sell, 100, 4) == std::vector<Trade>{{1, 2, 100, 4}});
    check(orderbook.get_bids() == std::vector<Level>{{100, 6}});
    check(add(orderbook, 3, Side::Sell, 100, 9) == std::vector<Trade>{{1, 3, 100, 6}});
    check(orderbook.get_bids().empty());
    check(orderbook.get_asks() == std::vector<Level>{{100, 3}});
}

void test_best_price_then_oldest_order_matches_first()
{
    Orderbook orderbook;
    add(orderbook, 1, Side::Sell, 101, 5);
    add(orderbook, 2, Side::Sell, 100, 5);
    add(orderbook, 3, Side::Sell, 100, 5);
    check(add(orderbook, 4, Side::Buy, 101, 12) ==
          std::vector<Trade>{{4, 2, 100, 5}, {4, 3, 100, 5}, {4, 1, 101, 2}});
    check(orderbook.get_asks() == std::vector<Level>{{101, 3}});
}

void test_invalid_orders_are_rejected()
{
    Orderbook orderbook;
    add(orderbook, 1, Side::Buy, 100, 10);
    check(!add(orderbook, 1, Side::Sell, 100, 10));
    check(!add(orderbook, 2, Side::Buy, 100, 0));
    check(!orderbook.add_order(nullptr));
    check(orderbook.get_bids() == std::vector<Level>{{100, 10}});
}

void test_cancel()
{
    Orderbook orderbook;
    add(orderbook, 1, Side::Buy, 100, 10);
    add(orderbook, 2, Side::Buy, 100, 5);
    check(orderbook.cancel_order(1));
    check(!orderbook.cancel_order(1));
    check(orderbook.get_bids() == std::vector<Level>{{100, 5}});
    check(add(orderbook, 3, Side::Sell, 100, 5) == std::vector<Trade>{{2, 3, 100, 5}});
    check(!orderbook.cancel_order(2));
}

int main()
{
    test_orders_rest_when_prices_do_not_cross();
    test_full_match_empties_book();
    test_partial_fill_leaves_remainder();
    test_best_price_then_oldest_order_matches_first();
    test_invalid_orders_are_rejected();
    test_cancel();

    if (failures == 0)
        std::cout << "all tests passed\n";

    return failures == 0 ? 0 : 1;
}
