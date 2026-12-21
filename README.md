# Orderbook

A limit order book and matching engine in C++20. Orders match by price-time priority: best price
first, then oldest order first at the same price.

It supports adding limit orders (with partial fills), cancelling by order ID, and reading the total
quantity at each price level.

<!-- screenshots -->

## Build and run

Needs CMake 3.20+ and a C++20 compiler. The benchmarks need Linux on x86-64.

```sh
cmake -B build && cmake --build build

build/orderbook     # demo
build/tests         # tests
build/benchmarks    # benchmarks; optional arguments: [repetitions] [workload name filter]
```

## Design

The first version used `std::map`, `std::list<std::shared_ptr<Order>>` and `std::unordered_map`.
Each order and price level was a separate heap allocation, so most operations chased pointers
around memory. The current version keeps everything in contiguous arrays.

```
```

| Part | Structure | Why |
|---|---|---|
| Prices | One sorted array per side, best price at the back | Most activity is near the best price, so few elements shift |
| Price level | Total quantity, plus its oldest and newest order | Reading depth doesn't visit individual orders |
| Orders | A pool, linked into a queue per level by 32-bit index | Freed slots are reused, and removing an order from its queue is O(1) |
| Order index | Open-addressing hash table with linear probing | A lookup usually touches one cache line |

### How orders are represented

An incoming `Order` has an ID, side, price and quantity. It first matches against the opposite side,
producing a `Trade` for each fill. Any remainder is stored as a 24-byte `RestingOrder`:

| Field | Purpose |
|---|---|
| `order_id` | Identifies the order in trades and cancels |
| `quantity` | Amount still unfilled |
| `level` | Index of its price level, which holds the price and side |
| `previous`, `next` | Indices of its neighbours in the queue |

To cancel, the order index finds the order's slot, and the order is unlinked from its queue. If its
price level is now empty, the level is removed too.

## Performance

Each benchmark replays the same simulated order flow through the original version (kept in
`bench/baseline`) and the current one.

| Workload | Before (ns/op) | After (ns/op) | Speedup | p99 latency (ns) |
|---|---:|---:|---:|---:|
| Mixed flow, 10k resting orders | 96.9 | 38.5 | 2.5x | 260 → 130 |
| Mixed flow, 100k resting orders | 105.5 | 42.4 | 2.5x | 330 → 140 |
| Add/cancel, 1k resting orders | 67.5 | 36.5 | 1.9x | 140 → 120 |
| Add/cancel, 100k resting orders | 99.2 | 38.9 | 2.6x | 310 → 110 |
| Add/cancel, 1M resting orders | 248.9 | 108.7 | 2.3x | 790 → 450 |
| Large orders, ~20 fills each | 6,681 | 1,264 | 5.3x | 14,900 → 2,740 |
| Add only, from empty | 84.3 | 75.6 | 1.1x | 180 → 230 |
| Sparse prices (worst case) | 189.5 | 384.8 | 0.5x | 300 → 900 |

Mixed flow is roughly 50% adds, 45% cancels and 5% orders that trade immediately. At 100k resting
orders, cache misses fell from 6.4 to 3.0 per operation.

Measured on a Ryzen 5 5600 with GCC 16 at `-O3`, pinned to one core. Times are the median of 11
runs; latencies include about 20 ns of timer overhead.

**Trade-off:** the sorted price array is slower when orders are scattered over a very wide price
range, because adding or removing a level shifts many elements. The worst case above spreads 20k
orders over 100k prices.

## Testing

Alongside the unit tests, 400k random operations are replayed through both versions, checking that
their trades, cancels and book contents agree.
