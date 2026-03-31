#include "thread_pool_group.h"

ThreadPoolGroup::ThreadPoolGroup( size_t minThreads, 
                                  size_t maxThreads, 
                                  size_t maxPools, 
                                  size_t queueThreshold )
    : maxPools_(maxPools)
    , queueThreshold_(queueThreshold) 
{
    minThreads_ = std::max(minThreads, (size_t)2);
    maxThreads_ = std::max(minThreads, maxThreads);
}

ThreadPoolGroup::~ThreadPoolGroup()
{}

CommonFut ThreadPoolGroup::Enqueue( Task && task )
{

    std::shared_ptr<ThreadPool> bestPool;
    float minLoad = std::numeric_limits<float>::max();
    {
        std::unique_lock<std::mutex> lock(mutex_);

        for (auto& pool : pools_) 
        {
            float load = pool->LoadLine();
            if (load < minLoad) 
            {
                minLoad = load;
                bestPool = pool;
            }
        }


        if (!bestPool || minLoad > 3.0) 
        {
            if (pools_.size() < maxPools_)
            {
                bestPool = CreateNewPool();
            }
        }
    }


    if (bestPool) 
    {
        return bestPool->Enqueue(std::forward<Task>(task));

    }

    auto promise = std::make_shared<Promise>();
    auto future = promise->get_future();

    promise->set_exception(
        std::make_exception_ptr(std::runtime_error("No high priority pool available"))
    );
    return future;
}

size_t ThreadPoolGroup::PoolCount()
{
    std::unique_lock<std::mutex> lock(mutex_);
    return pools_.size();
}

bool ThreadPoolGroup::ReducePoolCount()
{
    std::unique_lock<std::mutex> lock(mutex_);
    if (pools_.size() > 1) 
    {

        auto it = std::min_element(pools_.begin(), pools_.end(),
                                    [](const std::shared_ptr<ThreadPool>& a, const std::shared_ptr<ThreadPool>& b) {
                                        return a->LoadLine() < b->LoadLine();
                                    });

        (*it)->Stop();
        pools_.erase(it);
        return true;
    }
    return false;
}

void ThreadPoolGroup::SetHighLevel()
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto& pool : pools_) 
    {
        pool->SetHighMode();
    }
}

void ThreadPoolGroup::SetAutoLevel()
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto& pool : pools_) 
    {
        pool->SetAutoMode();
    }
}

void ThreadPoolGroup::SetLowLevel()
{
    std::unique_lock<std::mutex> lock(mutex_);
    for (auto& pool : pools_) 
    {
        pool->SetLowMode();
    }
}

size_t ThreadPoolGroup::TotalThreads()
{
    std::unique_lock<std::mutex> lock(mutex_);
    size_t total = 0;
    for (auto& pool : pools_) 
    {
        total += pool->WorkersCount();
    }
    return total;
}

size_t ThreadPoolGroup::TotalTasks()
{
    std::unique_lock<std::mutex> lock(mutex_);
    size_t total = 0;
    for (auto& pool : pools_) 
    {
        total += pool->TaskCount();
    }
    return total;
}

std::shared_ptr<ThreadPool> ThreadPoolGroup::CreateNewPool()
{
    auto pool = std::make_shared<ThreadPool>(minThreads_, maxThreads_);
    pools_.push_back(pool);
    return pool;
}
