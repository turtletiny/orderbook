#pragma once

#include <cstdint>
#include <vector>

// Contiguous storage addressed by 32-bit index. Released slots are reused most-recent-first, as
// they are the likeliest to still be in cache. Indices survive growth; references do not.
template <typename T> class Pool
{
public:
    std::uint32_t acquire(const T& value)
    {
        if (free_slots.empty())
        {
            items.push_back(value);
            return static_cast<std::uint32_t>(items.size() - 1);
        }

        const std::uint32_t slot = free_slots.back();
        free_slots.pop_back();
        items[slot] = value;
        return slot;
    }

    void release(std::uint32_t slot) { free_slots.push_back(slot); }

    T& operator[](std::uint32_t slot) { return items[slot]; }
    const T& operator[](std::uint32_t slot) const { return items[slot]; }

private:
    std::vector<T> items;
    std::vector<std::uint32_t> free_slots;
};
