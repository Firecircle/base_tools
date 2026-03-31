#pragma once

#include <array>
#include <type_traits>
#include <cstddef>
#include <cstring>
#include "capacity_utils.h"

template <typename T>
class SharedCircleBufferReader;
template <typename T>
class UniqueCircleBufferWritter;
template <typename T, size_t Capacity>
class CircleBufferAccessor;



template <typename T, size_t Capacity>
class AlignedCircularBuffer
{
    friend class SharedCircleBufferReader<CircleBufferAccessor<T, Capacity>>;
    friend class UniqueCircleBufferWritter<CircleBufferAccessor<T, Capacity>>;
    friend class CircleBufferAccessor<T, Capacity>;
private:
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    static_assert((Capacity & (Capacity + 1) ) == 0, "capacity + 1 must be  a power of two" );

    static constexpr size_t ALIGNMENT = 16;    // 16字节对齐（匹配ARMv8架构）
    static constexpr size_t UNIT_SIZE = ALIGNMENT;
    static constexpr size_t UNITS_PER_ELEMENT = (sizeof(T) + UNIT_SIZE - 1) / UNIT_SIZE;
    static constexpr size_t PER_ELEMENT_SIZE = UNITS_PER_ELEMENT * UNIT_SIZE;

    struct alignas(ALIGNMENT) Header
    {
        size_t head_;
        size_t tail_;
    };

    Header                                                                  header_;
    alignas(ALIGNMENT) std::array<char, (Capacity + 1) * PER_ELEMENT_SIZE>  memoryPool_;

private:
    explicit AlignedCircularBuffer();


    void PushData( const T* data, size_t count);

    bool Push(const T& value);

    bool At(size_t index,T&data);

    bool Get(size_t begin, T* data, size_t length);

    size_t Size() const;
};



template<typename T, size_t Capacity>
AlignedCircularBuffer<T, Capacity>::AlignedCircularBuffer()
    : header_{0, 0}
{}

template<typename T, size_t Capacity>
void AlignedCircularBuffer<T, Capacity>::PushData(const T* data, size_t count)
{
    if(0 == count)
    {
        return;
    }
    for(size_t i = 0; i < count; ++i)
    {
        Push(data[i]);
    }
}

template<typename T, size_t Capacity>
bool AlignedCircularBuffer<T, Capacity>::Push(const T& value)
{
    size_t nextTail = (header_.tail_ + 1) & Capacity;

    if(nextTail == header_.head_)
    {
        header_.head_ = (header_.head_ + 1) & Capacity;
    }

    // 计算内存地址并正确放置数据
    char* dest = memoryPool_.data() + header_.tail_ * PER_ELEMENT_SIZE;

    std::memcpy(dest, &value, sizeof(T));
    header_.tail_ = nextTail;
    return true;
}

template<typename T, size_t Capacity>
bool AlignedCircularBuffer<T, Capacity>::At(size_t index, T& data)
{
    if(index >= Size())
    {
        return false;
    }
    size_t actualIndex = (header_.head_ + index) & Capacity;
    char* dest = memoryPool_.data() + actualIndex * PER_ELEMENT_SIZE;
    std::memcpy(&data, dest, sizeof(T));
    return true;
}

template<typename T, size_t Capacity>
bool AlignedCircularBuffer<T, Capacity>::Get(size_t begin, T* data, size_t length)
{
    if(begin >= Size() || begin + length > Size())
    {
        return false;
    }
    

    for(size_t i = 0; i < length; ++i)
    {
        size_t idx = (header_.head_ + begin + i) & Capacity;
        char* dest = memoryPool_.data() + idx * PER_ELEMENT_SIZE;
        std::memcpy(data + i, dest, sizeof(T));
    }
    return true;
}

template<typename T, size_t Capacity>
size_t AlignedCircularBuffer<T, Capacity>::Size() const
{
    return (header_.tail_ - header_.head_ + (Capacity + 1)) & Capacity;
}
