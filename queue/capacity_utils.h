#pragma once
#include <type_traits>
#include <limits>

template<size_t RequestedCapacity>

constexpr size_t CalculateValidCapacity() noexcept 
{
    // 检查输入是否过大，可能导致溢出
    if constexpr (RequestedCapacity >= (std::numeric_limits<size_t>::max() >> 1)) 
    {
        return (std::numeric_limits<size_t>::max() >> 1) - 1;
    }

    size_t n = RequestedCapacity + 1;

    if (n <= 1) 
    {
        return 1;
    }

    if (n > (std::numeric_limits<size_t>::max() >> 1)) 
    {
        return (std::numeric_limits<size_t>::max() >> 1) - 1;
    }

    --n;
    n |= n >> 1;
    n |= n >> 2;
    n |= n >> 4;
    n |= n >> 8;
    n |= n >> 16;
    if constexpr (sizeof(size_t) >= 8) 
    {
        n |= n >> 32;
    }
    ++n;

    if (n == 0) 
    {
        return (std::numeric_limits<size_t>::max() >> 1) - 1;
    }

    return n - 1;
}

template<size_t RequestedCapacity>
inline constexpr size_t ValidCapacityV = CalculateValidCapacity<RequestedCapacity>();