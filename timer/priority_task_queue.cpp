#include "priority_task_queue.h"
#include <chrono>

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

template<typename T>
inline PriorTask<T>::PriorTask( T&& priority, 
                                Task&& task )
    : priority_(std::forward<T>(priority))
    , task_(std::forward<Task>(task)) 
{}

template<typename T>
void PriorTask<T>::Execute()
{
    task_(); 
}

template<typename T>
Task&& PriorTask<T>::TaskImpl()
{
    return std::move(task_);
}


template<typename T>
bool MinHeapComparator<T>::operator()( const std::shared_ptr<PriorTask<T>>& a,
                                       const std::shared_ptr<PriorTask<T>>& b ) const
{
    return a->Priority() > b->Priority();
}

template<typename T>
bool MaxHeapComparator<T>::operator()( const std::shared_ptr<PriorTask<T>>& a, 
                                       const std::shared_ptr<PriorTask<T>>& b ) const
{
    // 优先级小的排在前面（最小堆）
    return a->Priority() < b->Priority();
}

template<typename T, typename C>
void PriorityTaskQueue<T, C>::Push( T&& priority, 
                                    Task&& task )
{
    queue_.emplace(std::make_shared<PriorTask<T>>(
        std::forward<T>(priority), 
        std::forward<Task>(task)
    ));
}

template<typename T, typename C>
void PriorityTaskQueue<T, C>::Push( std::shared_ptr<PriorTask<T>> task )
{
    queue_.push(task);
}

template<typename T, typename C>
void PriorityTaskQueue<T, C>::Pop()
{
    queue_.pop();  
}

template<typename T, typename C>
std::shared_ptr<PriorTask<T>> PriorityTaskQueue<T, C>::Top()
{
    return queue_.top();
}

template<typename T, typename C>
size_t PriorityTaskQueue<T, C>::Size() const
{
    return queue_.size(); 
}

template<typename T, typename C>
bool PriorityTaskQueue<T, C>::Empty() const
{
    return queue_.empty(); 
}

// 显式实例化模板，解决链接错误
template class PriorTask<TimePoint>;
template class MinHeapComparator<TimePoint>;
template class PriorityTaskQueue<TimePoint, MinHeapComparator<TimePoint>>;