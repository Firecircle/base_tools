#pragma once

#include <atomic>
#include <array>
#include <type_traits>
#include <cstring>
#include "capacity_utils.h"


template <typename T, size_t Capacity>
class AlignedCircularQueue {
private:
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    static_assert((Capacity & (Capacity + 1) ) == 0, "capacity + 1 must be  a power of two" );

    static constexpr size_t ALIGNMENT = 16;    // 16字节对齐（匹配ARMv8架构）
    static constexpr size_t UNIT_SIZE = ALIGNMENT;
    static constexpr size_t UNITS_PER_ELEMENT = (sizeof(T) + UNIT_SIZE - 1) / UNIT_SIZE;
    static constexpr size_t PER_ELEMENT_SIZE = UNITS_PER_ELEMENT * UNIT_SIZE;

    struct alignas(ALIGNMENT) Header 
    {
        std::atomic<size_t> head_;
        std::atomic<size_t> tail_;
    };

    Header                                                                  header_;
    alignas(ALIGNMENT) std::array<char, (Capacity + 1) * PER_ELEMENT_SIZE>  memoryPool_;

public:
    AlignedCircularQueue();

    bool Push(const T& value);

    bool Pop(T& value);

    size_t Size() const;

    void Reset() noexcept;
};

template<typename T, size_t Capacity>
inline AlignedCircularQueue<T, Capacity>::AlignedCircularQueue()
    : header_{0, 0}
{}

template<typename T, size_t Capacity>
bool AlignedCircularQueue<T, Capacity>::Push(const T& value)
{
    size_t tail = header_.tail_.load(std::memory_order_acquire);
    size_t nextTail = (tail + 1) & Capacity;

    if(nextTail == header_.head_.load(std::memory_order_acquire))
    {
        return false; // 缓冲区满
    }

    // 计算内存地址并确保正确性
    char* dest = memoryPool_.data() + tail * PER_ELEMENT_SIZE;

    std::memcpy(dest, &value, sizeof(T));
    header_.tail_.store(nextTail, std::memory_order_release);
    return true;
}

template<typename T, size_t Capacity>
bool AlignedCircularQueue<T, Capacity>::Pop(T& value)
{
    size_t head = header_.head_.load(std::memory_order_acquire);
    if(head == header_.tail_.load(std::memory_order_acquire))
    {
        return false; // 缓冲区为空
    }
    size_t nextHead = (head + 1) & Capacity;
    char* src = memoryPool_.data() + head * PER_ELEMENT_SIZE;
    std::memcpy(&value, src, sizeof(T));
    header_.head_.store(nextHead, std::memory_order_release);
    return true;
}

template<typename T, size_t Capacity>
size_t AlignedCircularQueue<T, Capacity>::Size() const
{
    return (header_.tail_ - header_.head_ + (Capacity + 1)) & Capacity;
}

template<typename T, size_t Capacity>
void AlignedCircularQueue<T, Capacity>::Reset() noexcept 
{
    // 重置 head 和 tail 到初始状态
    header_.head_.store(0, std::memory_order_release);
    header_.tail_.store(0, std::memory_order_release);
}

 // 别名模板，简化使用
template<typename T, size_t RequestedCapacity>
using AutoSizedCircularQueue = AlignedCircularQueue<T, ValidCapacityV<RequestedCapacity>>;