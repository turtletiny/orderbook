#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

// Flat hash map from order id to a slot in the order pool. Uses linear probing so a lookup normally
// touches a single cache line, and backward-shift deletion so heavy cancel traffic leaves no
// tombstones behind.
class OrderIndex
{
public:
    static constexpr std::uint32_t not_found = std::numeric_limits<std::uint32_t>::max();

    OrderIndex() : entries(initial_capacity) {}

    std::size_t size() const { return count; }

    bool contains(std::uint64_t order_id) const
    {
        return entries[probe(order_id)].slot != not_found;
    }

    // The id must not already be present.
    void insert(std::uint64_t order_id, std::uint32_t slot)
    {
        if ((count + 1) * 2 > entries.size())
            grow();

        entries[probe(order_id)] = Entry{order_id, slot};
        ++count;
    }

    // Removes the id and returns its slot, or not_found.
    std::uint32_t take(std::uint64_t order_id)
    {
        std::size_t hole = probe(order_id);
        const std::uint32_t slot = entries[hole].slot;
        if (slot == not_found)
            return not_found;

        // Close the gap: pull back every following entry whose probe path passes through the hole.
        const std::size_t mask = entries.size() - 1;
        for (std::size_t i = (hole + 1) & mask; entries[i].slot != not_found; i = (i + 1) & mask)
        {
            const std::size_t distance_from_home = (i - home(entries[i].order_id)) & mask;
            if (distance_from_home >= ((i - hole) & mask))
            {
                entries[hole] = entries[i];
                hole = i;
            }
        }

        entries[hole].slot = not_found;
        --count;
        return slot;
    }

private:
    struct Entry
    {
        std::uint64_t order_id = 0;
        std::uint32_t slot = not_found;
    };

    static constexpr std::size_t initial_capacity = 16; // must be a power of two

    // Fibonacci hashing: spreads sequential ids evenly and takes the well-mixed high bits.
    std::size_t home(std::uint64_t order_id) const
    {
        return (order_id * 0x9E3779B97F4A7C15ull) >> (64 - std::countr_zero(entries.size()));
    }

    // Position of the id if present, otherwise of the empty entry where it belongs.
    std::size_t probe(std::uint64_t order_id) const
    {
        const std::size_t mask = entries.size() - 1;
        std::size_t i = home(order_id);
        while (entries[i].slot != not_found && entries[i].order_id != order_id)
            i = (i + 1) & mask;
        return i;
    }

    void grow()
    {
        const auto old = std::exchange(entries, std::vector<Entry>(entries.size() * 2));
        for (const Entry& entry : old)
            if (entry.slot != not_found)
                entries[probe(entry.order_id)] = entry;
    }

    std::vector<Entry> entries;
    std::size_t count = 0;
};
