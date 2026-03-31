#include "task_poster.h"
#include "thread_pool.h"
#include "thread_pool_group.h"
#include "single_task_processor.h"
#include "single_threded_processor.h"

template<typename T>
inline TaskPoster<T>::TaskPoster( std::shared_ptr<T> t )
    : executor_(t)
{}

template<typename T>
CommonFut TaskPoster<T>::Enqueue( Task && t )
{
    return executor_->Enqueue(std::forward<Task>(t));
}

template class TaskPoster<ThreadPool>;
template class TaskPoster<ThreadPoolGroup>;
template class TaskPoster<SingleTaskProcessor>;
template class TaskPoster<SingleThreadedProcessor>;