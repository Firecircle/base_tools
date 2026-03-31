#include "thread_pool_manager.h"

ThreadPoolManager& ThreadPoolManager::Instance()
{
    static ThreadPoolManager ins;
    return ins;
}
void ThreadPoolManager::SetParam(
    int maxSingleProcessorSize, 
    int maxExclusivePoolSize, 
    int minExclusivePoolThreads, 
    int maxExclusivePoolThreads, 
    int minPriorityExecutorThreads, 
    int maxPriorityExecutorThreads, 
    int maxPriorityExecutorPools, 
    int maxPriorityExecutorQueueSize, 
    int minCommonExecutorThreads, 
    int maxCommonExecutorThreads)
{
    maxSingleProcessorSize_ = maxSingleProcessorSize;
    maxExclusivePoolSize_ = maxExclusivePoolSize;
    minExclusivePoolThreads_ = minExclusivePoolThreads;
    maxExclusivePoolThreads_ = maxExclusivePoolThreads;
    minPriorityExecutorThreads_ = minPriorityExecutorThreads;
    maxPriorityExecutorThreads_ = maxPriorityExecutorThreads;
    maxPriorityExecutorPools_ = maxPriorityExecutorPools;
    maxPriorityExecutorQueueSize_ = maxPriorityExecutorQueueSize;
    minCommonExecutorThreads_ = minCommonExecutorThreads;
    maxCommonExecutorThreads_ = maxCommonExecutorThreads;
}

SingleTaskPosterPtr ThreadPoolManager::ApplyForSingleTask()
{
    UniqueSpinLock uLock(lock_);
   /* if (singleTaskExecutors_.size() >= maxSingleProcessorSize_)
    {
        return nullptr;
    }*/
    auto processor = std::make_shared<SingleTaskProcessor>();
    //singleTaskExecutors_.push_back(processor);
    return std::make_shared<SingleTaskPoster>(processor);
}

ThreadTaskPosterPtr ThreadPoolManager::ApplyForSingleThreadedTask()
{
    UniqueSpinLock uLock(lock_);
    //if (exculsiveThreadExecutors_.size() >= maxSingleProcessorSize_)
    //{
    //    return nullptr;
    //}
    auto processor = std::make_shared<SingleThreadedProcessor>();
    //exculsiveThreadExecutors_.push_back(processor);
    return std::make_shared<ThreadTaskPoster>(processor);
}

PoolTaskPosterPtr ThreadPoolManager::ApplyForSinglePoolTask()
{
    UniqueSpinLock uLock(lock_);
 /*   if (exclusiveExecutors_.size() >= maxExclusivePoolSize_)
    {
        return nullptr;
    }*/
    auto processor = std::make_shared<ThreadPool>(minExclusivePoolThreads_, maxExclusivePoolThreads_);
    //exclusiveExecutors_.push_back(processor);
    return std::make_shared<PoolTaskPoster>(processor);
}

PriorityTaskPosterPtr ThreadPoolManager::ApplyForPriorityTask()
{
    UniqueSpinLock uLock(lock_);
    if (nullptr == priorityExecutor_)
    {
        priorityExecutor_ = std::make_shared<ThreadPoolGroup>(minPriorityExecutorThreads_, 
                                                               maxPriorityExecutorThreads_, 
                                                               maxPriorityExecutorPools_,
                                                               maxPriorityExecutorQueueSize_);
    }

    return std::make_shared<PriorityTaskPoster>(priorityExecutor_);
}

CommonTaskPosterPtr ThreadPoolManager::ApplyForCommonTask()
{
    UniqueSpinLock uLock(lock_);
    if (nullptr == commonExecutor_)
    {
        commonExecutor_ = std::make_shared<ThreadPool>(minCommonExecutorThreads_, 
                                                        maxCommonExecutorThreads_);
    }

    return std::make_shared<CommonTaskPoster>(commonExecutor_);
}
