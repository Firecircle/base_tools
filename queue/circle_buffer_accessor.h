#pragma once

#include <infi-common/thread/spin_lock.h>
#include "circle_buffer.h"
#include "capacity_utils.h"



template <typename T>
class SharedCircleBufferReader;

template <typename T>
class UniqueCircleBufferWritter;

template <typename T, size_t Capacity>
class CircleBufferAccessor
{
    friend class SharedCircleBufferReader<CircleBufferAccessor<T, Capacity>>;
    friend class UniqueCircleBufferWritter<CircleBufferAccessor<T, Capacity>>;
public:
    using value_type = T;  // 
    explicit CircleBufferAccessor();

private:
    void ApplyForRead();
    void ApplyForWrite();
    
    //通知
    void HaveReaded();
    void HaveWritten();

    AlignedCircularBuffer<T, Capacity>& Buffer();

private:
    SpinLock                                lock_;
    bool                                    isWritting_ = false;
    std::atomic<size_t>                     readerNum_ = 0;
    AlignedCircularBuffer<T, Capacity>      buffer_;
    
};

// 别名模板，简化使用
template<typename T, size_t RequestedCapacity>
using AutoSizedCircleBufferAccessor = CircleBufferAccessor<T, ValidCapacityV<RequestedCapacity>>;

template <typename Accessor>
class SharedCircleBufferReader
{
public:
    SharedCircleBufferReader(Accessor& accessor);
    ~SharedCircleBufferReader();

    bool At(size_t index, typename Accessor::value_type& data);

    bool Get(size_t begin, typename Accessor::value_type* data, size_t length);

    size_t Size() const;

private:
    Accessor&                          accessor_;
};

template <typename Accessor>
class UniqueCircleBufferWritter
{
public:
    UniqueCircleBufferWritter(Accessor& accessor);
    ~UniqueCircleBufferWritter();
    void PushData( const typename Accessor::value_type* data, size_t count);

    bool Push(const typename Accessor::value_type& value);

    size_t Size() const;
private:
    Accessor&                          accessor_;
};


template<typename T, size_t Capacity>
CircleBufferAccessor<T, Capacity>::CircleBufferAccessor()
{}

template<typename T, size_t Capacity>
void CircleBufferAccessor<T, Capacity>::ApplyForRead()
{
    UniqueSpinLock uLock(lock_);
    while(isWritting_);
    ++readerNum_;
}

template<typename T, size_t Capacity>
void CircleBufferAccessor<T, Capacity>::ApplyForWrite()
{
    UniqueSpinLock uLock(lock_);
    while(isWritting_ || readerNum_ > 0);
    isWritting_ = true;
}

template<typename T, size_t Capacity>
void CircleBufferAccessor<T, Capacity>::HaveReaded()
{
    readerNum_.fetch_sub(1);
}

template<typename T, size_t Capacity>
void CircleBufferAccessor<T, Capacity>::HaveWritten()
{
    isWritting_ = false;
}

template<typename T, size_t Capacity>
AlignedCircularBuffer<T, Capacity>& CircleBufferAccessor<T, Capacity>::Buffer()
{
    // TODO: 在此处添加 return 语句
    return buffer_;
}



template<typename Accessor>
SharedCircleBufferReader<Accessor>::SharedCircleBufferReader(Accessor& accessor)
    : accessor_(accessor)
{
    accessor_.ApplyForRead();
}

template<typename Accessor>
SharedCircleBufferReader<Accessor>::~SharedCircleBufferReader()
{
    accessor_.HaveReaded();
}

template<typename Accessor>
bool SharedCircleBufferReader<Accessor>::At(size_t index, typename Accessor::value_type& data)
{
    return accessor_.Buffer().At(index, data);
}

template<typename Accessor>
bool SharedCircleBufferReader<Accessor>::Get(size_t begin, typename Accessor::value_type* data, size_t length)
{
    return accessor_.Buffer().Get(begin, data, length);
}

template<typename Accessor>
size_t SharedCircleBufferReader<Accessor>::Size() const
{
    return accessor_.Buffer().Size();
}


template<typename Accessor>
UniqueCircleBufferWritter<Accessor>::UniqueCircleBufferWritter(Accessor& accessor)
    : accessor_(accessor)
{
    accessor_.ApplyForWrite();
}

template<typename Accessor>
UniqueCircleBufferWritter<Accessor>::~UniqueCircleBufferWritter()
{
    accessor_.HaveWritten();
}

template<typename Accessor>
void UniqueCircleBufferWritter<Accessor>::PushData(const typename Accessor::value_type* data, size_t count)
{
    accessor_.Buffer().PushData(data, count);
}

template<typename Accessor>
bool UniqueCircleBufferWritter<Accessor>::Push(const typename Accessor::value_type& value)
{
    return accessor_.Buffer().Push(value);
}

template<typename Accessor>
size_t UniqueCircleBufferWritter<Accessor>::Size() const
{
    return accessor_.Buffer().Size();
}