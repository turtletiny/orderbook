#include <cstdint>
#include <iostream>
#include <memory>
#include <random>
#include <source_location>
#include <vector>

#include "BaselineOrderbook.h"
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
    return orderbook.add_order(Order{order_id, side, price, quantity});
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

void test_cancel_from_middle_keeps_time_priority()
{
    Orderbook orderbook;
    add(orderbook, 1, Side::Buy, 100, 1);
    add(orderbook, 2, Side::Buy, 100, 2);
    add(orderbook, 3, Side::Buy, 100, 3);
    check(orderbook.cancel_order(2));
    add(orderbook, 4, Side::Buy, 100, 4);
    check(orderbook.get_bids() == std::vector<Level>{{100, 8}});
    check(add(orderbook, 5, Side::Sell, 100, 8) ==
          std::vector<Trade>{{1, 5, 100, 1}, {3, 5, 100, 3}, {4, 5, 100, 4}});
}

// Replays random traffic through this book and the original implementation; every observable result
// must agree. Ids are drawn from a small range so duplicates, re-use and missed cancels are common.
void test_matches_baseline(std::uint32_t seed, std::int32_t price_range, std::uint64_t id_range,
                           std::uint64_t id_stride)
{
    std::mt19937 rng{seed};
    const auto random = [&rng](std::uint64_t low, std::uint64_t high)
    { return std::uniform_int_distribution<std::uint64_t>{low, high}(rng); };

    Orderbook orderbook;
    BaselineOrderbook baseline;

    for (int i = 0; i < 100'000; ++i)
    {
        const auto order_id = random(0, id_range) * id_stride;
        if (random(0, 99) < 40)
        {
            check(orderbook.cancel_order(order_id) == baseline.cancel_order(order_id));
        }
        else
        {
            const auto side = random(0, 1) == 0 ? Side::Buy : Side::Sell;
            // Centred on zero so negative prices are covered.
            const auto price = static_cast<std::int32_t>(random(0, 2 * price_range)) - price_range;
            const auto quantity = static_cast<std::uint32_t>(random(0, 50));
            check(add(orderbook, order_id, side, price, quantity) ==
                  baseline.add_order(std::make_shared<Order>(order_id, side, price, quantity)));
        }

        check(orderbook.size() == baseline.size());
        if (i % 16 == 0)
        {
            check(orderbook.get_bids() == baseline.get_bids());
            check(orderbook.get_asks() == baseline.get_asks());
        }
    }
}

int main()
{
    test_orders_rest_when_prices_do_not_cross();
    test_full_match_empties_book();
    test_partial_fill_leaves_remainder();
    test_best_price_then_oldest_order_matches_first();
    test_invalid_orders_are_rejected();
    test_cancel();
    test_cancel_from_middle_keeps_time_priority();
    test_matches_baseline(1, 5, 200, 1);
    test_matches_baseline(2, 100, 5'000, 1);
    test_matches_baseline(3, 1'000, 5'000, std::uint64_t{1} << 40);
    test_matches_baseline(4, 20, 50, 0x0123456789ABCDEF);

    if (failures == 0)
        std::cout << "all tests passed\n";

    return failures == 0 ? 0 : 1;
}
