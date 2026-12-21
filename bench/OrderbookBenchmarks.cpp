// Replays identical, pre-generated order flow through the original node-based book and the current
// one, reporting throughput, hardware cache misses (Linux, where permitted) and per-operation
// latency.
//
// usage: benchmarks [repetitions] [workload name filter]

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <x86intrin.h>

#include "BaselineOrderbook.h"
#include "Orderbook.h"

namespace
{
using Clock = std::chrono::steady_clock;

struct Operation
{
    std::uint64_t order_id;
    std::int32_t price;
    std::uint32_t quantity; // zero means cancel
    Side side;
};

struct Workload
{
    std::string name;
    std::vector<Operation> setup; // untimed
    std::vector<Operation> timed;
};

// The baseline's interface requires a shared_ptr, so creating it is part of the cost of an add.
auto add(BaselineOrderbook& book, const Operation& op)
{
    return book.add_order(std::make_shared<Order>(op.order_id, op.side, op.price, op.quantity));
}

auto add(Orderbook& book, const Operation& op)
{
    return book.add_order(Order{op.order_id, op.side, op.price, op.quantity});
}

// Returns a value derived from the result, so that work cannot be optimised away and so that the
// two implementations can be checked against each other.
template <typename Book> std::uint64_t apply(Book& book, const Operation& op)
{
    if (op.quantity == 0)
        return book.cancel_order(op.order_id);

    std::uint64_t result = 0;
    if (const auto trades = add(book, op))
        for (const auto& trade : *trades)
            result += trade.quantity * (trade.bid_order_id ^ trade.ask_order_id);
    return result;
}

class Generator
{
public:
    explicit Generator(std::uint32_t seed) : rng{seed} {}

    // Rests away from the mid price, usually within a few ticks of it.
    Operation passive(double mean_distance, std::uint32_t max_quantity = 100)
    {
        const auto distance =
            1 + static_cast<std::int32_t>(std::exponential_distribution{1.0 / mean_distance}(rng));
        return passive_at(distance, max_quantity);
    }

    Operation passive_uniform(std::int32_t max_distance)
    {
        return passive_at(static_cast<std::int32_t>(random(1, max_distance)), 100);
    }

    // Priced through the opposite side of the book, so it always trades if there is liquidity.
    Operation aggressive(std::uint32_t max_quantity)
    {
        const Side side = random_side();
        return record({next_id++, side == Side::Buy ? mid + 1'000'000 : mid - 1'000'000,
                       static_cast<std::uint32_t>(random(1, max_quantity)), side},
                      false);
    }

    // Cancels a uniformly chosen live order.
    Operation cancel()
    {
        while (true)
        {
            const auto position = random(0, candidates.size() - 1);
            const auto order_id = candidates[position];
            candidates[position] = candidates.back();
            candidates.pop_back();
            if (book.cancel_order(order_id)) // false if it has since been filled
                return {order_id, 0, 0, Side::Buy};
        }
    }

    std::uint64_t random(std::uint64_t low, std::uint64_t high)
    {
        return std::uniform_int_distribution<std::uint64_t>{low, high}(rng);
    }

    std::size_t live() const { return book.size(); }

private:
    static constexpr std::int32_t mid = 10'000'000;

    Side random_side() { return random(0, 1) == 0 ? Side::Buy : Side::Sell; }

    Operation passive_at(std::int32_t distance, std::uint32_t max_quantity)
    {
        const Side side = random_side();
        return record({next_id++, side == Side::Buy ? mid - distance : mid + distance,
                       static_cast<std::uint32_t>(random(1, max_quantity)), side},
                      true);
    }

    Operation record(const Operation& op, bool rests)
    {
        apply(book, op);
        if (rests)
            candidates.push_back(op.order_id);
        return op;
    }

    std::mt19937 rng;
    Orderbook book; // tracks which orders are live
    std::vector<std::uint64_t> candidates;
    std::uint64_t next_id = 1;
};

Workload build_book(std::size_t count)
{
    Generator generator{1};
    Workload workload{"add only, from empty", {}, {}};
    for (std::size_t i = 0; i < count; ++i)
        workload.timed.push_back(generator.passive(50));
    return workload;
}

// Alternating add and cancel at a steady book size, after churning the book so that memory is laid
// out as it would be in a long-running process rather than in insertion order.
Workload churn(std::string name, std::size_t resting, std::size_t count, auto next_add)
{
    Generator generator{2};
    Workload workload{std::move(name), {}, {}};
    for (std::size_t i = 0; i < resting; ++i)
        workload.setup.push_back(next_add(generator));
    for (std::size_t i = 0; i < resting; ++i)
    {
        workload.setup.push_back(generator.cancel());
        workload.setup.push_back(next_add(generator));
    }
    for (std::size_t i = 0; i < count / 2; ++i)
    {
        workload.timed.push_back(generator.cancel());
        workload.timed.push_back(next_add(generator));
    }
    return workload;
}

// Large orders that each consume many small resting ones.
Workload sweep(std::size_t resting, std::size_t count)
{
    Generator generator{3};
    Workload workload{"sweeps, ~20 fills each", {}, {}};
    const auto add_passive = [&] { return generator.passive(50, 10); };
    for (std::size_t i = 0; i < resting; ++i)
        workload.setup.push_back(add_passive());
    for (std::size_t i = 0; i < resting; ++i)
    {
        workload.setup.push_back(generator.cancel());
        workload.setup.push_back(add_passive());
    }
    for (std::size_t i = 0; i < count; ++i)
        workload.timed.push_back(generator.aggressive(220));
    return workload;
}

// 50% add, 45% cancel, 5% aggressive: cancel-heavy, like real exchange traffic.
Workload mixed(std::size_t resting, std::size_t count)
{
    Generator generator{4};
    Workload workload{std::format("mixed flow, {}k resting", resting / 1000), {}, {}};
    const auto next = [&]
    {
        // Steer towards the target size so the book neither drains nor grows.
        const auto roll = generator.random(0, 99);
        if (roll < 5)
            return generator.aggressive(150);
        const bool should_add = generator.live() < resting ? roll < 60 : roll < 50;
        return should_add ? generator.passive(50) : generator.cancel();
    };
    for (std::size_t i = 0; i < resting; ++i)
        workload.setup.push_back(generator.passive(50));
    for (std::size_t i = 0; i < 2 * resting; ++i)
        workload.setup.push_back(next());
    for (std::size_t i = 0; i < count; ++i)
        workload.timed.push_back(next());
    return workload;
}

// Counts a hardware event in user space. Yields nothing if the kernel does not permit it.
class PerfCounter
{
public:
    PerfCounter(std::uint32_t type, std::uint64_t config)
    {
        perf_event_attr attributes{};
        attributes.size = sizeof(attributes);
        attributes.type = type;
        attributes.config = config;
        attributes.disabled = 1;
        attributes.exclude_kernel = 1;
        attributes.exclude_hv = 1;
        descriptor = static_cast<int>(syscall(SYS_perf_event_open, &attributes, 0, -1, -1, 0));
    }
    ~PerfCounter()
    {
        if (descriptor >= 0)
            close(descriptor);
    }
    PerfCounter(const PerfCounter&) = delete;
    PerfCounter& operator=(const PerfCounter&) = delete;

    void start()
    {
        if (descriptor < 0)
            return;
        ioctl(descriptor, PERF_EVENT_IOC_RESET, 0);
        ioctl(descriptor, PERF_EVENT_IOC_ENABLE, 0);
    }

    std::optional<double> stop()
    {
        if (descriptor < 0)
            return std::nullopt;
        ioctl(descriptor, PERF_EVENT_IOC_DISABLE, 0);
        std::uint64_t value = 0;
        if (read(descriptor, &value, sizeof(value)) != sizeof(value))
            return std::nullopt;
        return static_cast<double>(value);
    }

private:
    int descriptor = -1;
};

constexpr std::uint64_t l1d_read_misses = PERF_COUNT_HW_CACHE_L1D |
                                          (PERF_COUNT_HW_CACHE_OP_READ << 8) |
                                          (PERF_COUNT_HW_CACHE_RESULT_MISS << 16);

struct Samples
{
    std::vector<double> nanoseconds; // per operation, one per repetition
    std::vector<double> l1_misses;
    std::vector<double> cache_misses;
    std::vector<double> latencies; // every operation of the latency runs
    std::uint64_t checksum = 0;
};

double median(std::vector<double> values)
{
    if (values.empty())
        return -1;
    const auto middle = values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2);
    std::ranges::nth_element(values, middle);
    return *middle;
}

template <typename Book> void run_throughput(const Workload& workload, Samples& samples)
{
    Book book;
    for (const auto& op : workload.setup)
        apply(book, op);

    PerfCounter l1{PERF_TYPE_HW_CACHE, l1d_read_misses};
    PerfCounter cache{PERF_TYPE_HARDWARE, PERF_COUNT_HW_CACHE_MISSES};
    std::uint64_t checksum = 0;

    l1.start();
    cache.start();
    const auto start = Clock::now();
    for (const auto& op : workload.timed)
        checksum += apply(book, op);
    const auto elapsed = Clock::now() - start;
    const auto cache_count = cache.stop();
    const auto l1_count = l1.stop();

    const auto operations = static_cast<double>(workload.timed.size());
    samples.checksum = checksum + book.size();
    samples.nanoseconds.push_back(std::chrono::duration<double, std::nano>(elapsed).count() /
                                  operations);
    if (l1_count)
        samples.l1_misses.push_back(*l1_count / operations);
    if (cache_count)
        samples.cache_misses.push_back(*cache_count / operations);
}

std::uint64_t timestamp()
{
    unsigned int processor;
    const auto ticks = __rdtscp(&processor);
    _mm_lfence();
    return ticks;
}

double nanoseconds_per_tick()
{
    const auto start_time = Clock::now();
    const auto start = timestamp();
    while (Clock::now() - start_time < std::chrono::milliseconds{200})
        ;
    const auto ticks = timestamp() - start;
    return std::chrono::duration<double, std::nano>(Clock::now() - start_time).count() /
           static_cast<double>(ticks);
}

template <typename Book>
void run_latency(const Workload& workload, Samples& samples, double tick_length)
{
    Book book;
    for (const auto& op : workload.setup)
        apply(book, op);

    std::uint64_t checksum = 0;
    samples.latencies.reserve(samples.latencies.size() + workload.timed.size());
    for (const auto& op : workload.timed)
    {
        const auto start = timestamp();
        checksum += apply(book, op);
        samples.latencies.push_back(static_cast<double>(timestamp() - start) * tick_length);
    }
    if (checksum + book.size() != samples.checksum)
        std::abort();
}

double percentile(const std::vector<double>& sorted, double fraction)
{
    return sorted[static_cast<std::size_t>(fraction * static_cast<double>(sorted.size() - 1))];
}

// Building a depth snapshot, which the baseline does by visiting every resting order.
void report_snapshot(std::size_t resting, int repetitions)
{
    Generator generator{5};
    BaselineOrderbook baseline;
    Orderbook current;
    for (std::size_t i = 0; i < resting; ++i)
    {
        const auto op = generator.passive(50);
        apply(baseline, op);
        apply(current, op);
    }

    const auto measure = [repetitions](const auto& book)
    {
        std::vector<double> times;
        std::uint64_t total = 0;
        for (int i = 0; i < repetitions * 5; ++i)
        {
            const auto start = Clock::now();
            total += book.get_bids().front().quantity + book.get_asks().front().quantity;
            times.push_back(
                std::chrono::duration<double, std::micro>(Clock::now() - start).count());
        }
        if (total == 0)
            std::abort();
        return median(times);
    };

    if (baseline.get_bids() != current.get_bids() || baseline.get_asks() != current.get_asks())
        std::abort();
    const auto before = measure(baseline);
    const auto after = measure(current);
    std::cout << std::format("\nDepth snapshot, {} orders on {} levels: {:.2f} us -> {:.2f} us\n",
                             resting, current.get_bids().size() + current.get_asks().size(), before,
                             after);
}
}

int main(int argc, char** argv)
{
    const int repetitions = argc > 1 ? std::max(1, std::atoi(argv[1])) : 11;
    constexpr int latency_runs = 3;

    const auto near_mid = [](Generator& generator) { return generator.passive(50); };
    const auto scattered = [](Generator& generator) { return generator.passive_uniform(50'000); };

    std::vector<Workload> workloads;
    workloads.push_back(build_book(1'000'000));
    workloads.push_back(churn("add/cancel, 1k resting", 1'000, 1'000'000, near_mid));
    workloads.push_back(churn("add/cancel, 100k resting", 100'000, 1'000'000, near_mid));
    workloads.push_back(churn("add/cancel, 1M resting", 1'000'000, 1'000'000, near_mid));
    workloads.push_back(sweep(1'000'000, 20'000));
    workloads.push_back(mixed(10'000, 1'000'000));
    workloads.push_back(mixed(100'000, 1'000'000));
    workloads.push_back(churn("worst case: sparse prices", 20'000, 200'000, scattered));

    if (argc > 2)
        std::erase_if(workloads, [filter = std::string{argv[2]}](const Workload& workload)
                      { return workload.name.find(filter) == std::string::npos; });

    const double tick_length = nanoseconds_per_tick();
    std::vector<double> timer_costs;
    for (int i = 0; i < 100'000; ++i)
    {
        const auto start = timestamp();
        timer_costs.push_back(static_cast<double>(timestamp() - start) * tick_length);
    }

    std::vector<std::pair<Samples, Samples>> results;
    for (const auto& workload : workloads)
    {
        auto& [before, after] = results.emplace_back();
        // Interleaved so that frequency or background-load drift affects both alike.
        for (int i = 0; i < repetitions; ++i)
        {
            run_throughput<BaselineOrderbook>(workload, before);
            run_throughput<Orderbook>(workload, after);
        }
        if (before.checksum != after.checksum)
        {
            std::cerr << "implementations disagree on: " << workload.name << '\n';
            return 1;
        }
        for (int i = 0; i < latency_runs; ++i)
        {
            run_latency<BaselineOrderbook>(workload, before, tick_length);
            run_latency<Orderbook>(workload, after, tick_length);
        }
        std::ranges::sort(before.latencies);
        std::ranges::sort(after.latencies);
    }

    std::cout << std::format("Throughput, median of {} runs (baseline -> current)\n", repetitions);
    std::cout << std::format("{:<27}{:>18}{:>9}{:>18}{:>19}{:>19}\n", "workload", "ns/op",
                             "speedup", "M ops/s", "L1d misses/op", "cache misses/op");
    for (std::size_t i = 0; i < workloads.size(); ++i)
    {
        const auto& [before, after] = results[i];
        const auto old_time = median(before.nanoseconds);
        const auto new_time = median(after.nanoseconds);
        const auto pair = [](double a, double b, int precision)
        { return a < 0 ? "n/a" : std::format("{:.{}f} -> {:.{}f}", a, precision, b, precision); };
        std::cout << std::format("{:<27}{:>18}{:>8.2f}x{:>18}{:>19}{:>19}\n", workloads[i].name,
                                 pair(old_time, new_time, 1), old_time / new_time,
                                 pair(1e3 / old_time, 1e3 / new_time, 1),
                                 pair(median(before.l1_misses), median(after.l1_misses), 2),
                                 pair(median(before.cache_misses), median(after.cache_misses), 2));
    }

    std::cout << std::format(
        "\nLatency per operation in ns, including ~{:.0f} ns of timer overhead "
        "(baseline -> current)\n",
        median(timer_costs));
    std::cout << std::format("{:<27}{:>18}{:>18}{:>18}{:>18}\n", "workload", "p50", "p90", "p99",
                             "p99.9");
    for (std::size_t i = 0; i < workloads.size(); ++i)
    {
        std::cout << std::format("{:<27}", workloads[i].name);
        for (const double fraction : {0.5, 0.9, 0.99, 0.999})
            std::cout << std::format(
                "{:>18}",
                std::format("{:.0f} -> {:.0f}", percentile(results[i].first.latencies, fraction),
                            percentile(results[i].second.latencies, fraction)));
        std::cout << '\n';
    }

    report_snapshot(100'000, repetitions);
}
