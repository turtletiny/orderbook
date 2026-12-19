#include <cstdint>
#include <format>
#include <iostream>
#include <memory>
#include <ranges>
#include <string_view>

#include "Orderbook.h"

void print_book(const Orderbook& orderbook)
{
    std::cout << "  book:\n";
    for (const auto& [price, quantity] : orderbook.get_asks() | std::views::reverse)
        std::cout << std::format("    ask {:>5} x {}\n", price, quantity);
    for (const auto& [price, quantity] : orderbook.get_bids())
        std::cout << std::format("    bid {:>5} x {}\n", price, quantity);
    if (orderbook.size() == 0)
        std::cout << "    empty\n";
    std::cout << '\n';
}

void submit(Orderbook& orderbook, std::uint64_t order_id, Side side, std::int32_t price,
            std::uint32_t quantity)
{
    const std::string_view side_name = side == Side::Buy ? "buy" : "sell";
    std::cout << std::format("{} #{}: {} @ {}\n", side_name, order_id, quantity, price);

    const auto trades =
        orderbook.add_order(std::make_shared<Order>(order_id, side, price, quantity));

    if (!trades)
        std::cout << "  rejected\n";
    else
        for (const auto& trade : *trades)
            std::cout << std::format("  trade: buy #{} / sell #{}, {} @ {}\n", trade.bid_order_id,
                                     trade.ask_order_id, trade.quantity, trade.price);

    print_book(orderbook);
}

void cancel(Orderbook& orderbook, std::uint64_t order_id)
{
    std::cout << std::format("cancel #{}\n", order_id);
    if (!orderbook.cancel_order(order_id))
        std::cout << "  not found\n";

    print_book(orderbook);
}

int main()
{
    Orderbook orderbook;

    submit(orderbook, 1, Side::Buy, 99, 10);
    submit(orderbook, 2, Side::Buy, 100, 5);
    submit(orderbook, 3, Side::Sell, 102, 8);
    submit(orderbook, 4, Side::Sell, 101, 4);
    submit(orderbook, 5, Side::Buy, 102, 10);
    submit(orderbook, 6, Side::Sell, 99, 20);
    submit(orderbook, 6, Side::Sell, 103, 1);
    cancel(orderbook, 3);
    cancel(orderbook, 6);

    return 0;
}
