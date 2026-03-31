#include "thread_pool.h"
#include <future>

ThreadPool::ThreadPool( size_t minThreads, 
                        size_t maxThreads, 
                        ThreadPoolMode mode )
    : mode_(mode)
{
    minThreads_ = std::max(minThreads, (size_t)2);
    maxThreads_ = std::max(minThreads, maxThreads);
    for ( size_t i = 0; i < minThreads_; ++i )
    {
        AddThread();
    }

}

ThreadPool::~ThreadPool()
{
    Stop();
    
}

void ThreadPool::SetHighMode()
{
    std::unique_lock<std::mutex> lock(mutex_);
    mode_ = ThreadPoolMode::Max;
}

void ThreadPool::SetLowMode()
{
    std::unique_lock<std::mutex> lock(mutex_);
    mode_ = ThreadPoolMode::Min;
}

void ThreadPool::SetAutoMode()
{
    std::unique_lock<std::mutex> lock(mutex_);
    mode_ = ThreadPoolMode::Auto;
}

size_t ThreadPool::TaskCount()
{
    std::unique_lock<std::mutex> lock(mutex_);
    return tasks_.size();
}

size_t ThreadPool::WorkersCount()
{
    std::unique_lock<std::mutex> lock(mutex_);
    return workers_.size();
}

float ThreadPool::LoadLine()
{
    std::unique_lock<std::mutex> lock(mutex_);
    auto count = workers_.size();
    if ( tasks_.size() == 0 )
    {
        return 0;
    }
    return (float)( tasks_.size() + count ) / (float)count;
}

CommonFut ThreadPool::Enqueue( Task&& t )
{
    auto promise = std::make_shared<Promise>();
    auto future = promise->get_future();
    bool needExpand = false;

    { 
        std::unique_lock<std::mutex> lock(mutex_);
        idleWorkers_.clear();
        if ( stop_ )
        {
            promise->set_exception(
                std::make_exception_ptr(std::runtime_error("Processor stopped"))
            );
            return future;
        }

        tasks_.emplace([task = std::move(t), promise]()
                        {
                            try {
                                task();                     // 执行原始任务
                                promise->set_value();       // 成功时设置值
                            } catch (...) {
                                promise->set_exception(     // 捕获异常并设置
                                    std::current_exception()
                                );
                            }
                        });

        // Dynamically expand if needed
        auto size = workers_.size();
        needExpand = (mode_ == ThreadPoolMode::Max && size < maxThreads_) ||
            (mode_ == ThreadPoolMode::Auto && size < tasks_.size() && size < maxThreads_);
       
    }
    if(needExpand)
    {
        AddThread();
    }
    condition_.notify_one();
    return future;
}

void ThreadPool::Stop()
{
    idleWorkers_.clear();
    std::vector<ThreadPtr> allThreads;
    {
        std::unique_lock<std::mutex> lock(mutex_);
        stop_ = true;
        // 1. 收集所有线程
        for(auto& [id, thread] : workers_)
        {
            allThreads.push_back(std::move(thread));
        }
    }
    condition_.notify_all();
    
    // 3. 安全地 join
    for(auto& thread : allThreads)
    {
        if(thread && thread->joinable())
        {
            thread->join();
        }
        
    }
}

ThreadPtr ThreadPool::CreateThread()
{
    return std::make_shared<std::thread>( 
        [this]()
        {
            while (true) 
            {
                TaskPkg task;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    if ( stop_ )
                    {
                        return;
                    }
                    
                    if (!tasks_.empty()) 
                    {
                        task = std::move(tasks_.front());
                        tasks_.pop();
                    }
                    else 
                    {
                        if(Free())
                        {
                            return;
                        };
                        condition_.wait(lock, [this]
                            {
                                return stop_ || !tasks_.empty();
                            });
                        continue;
                    }
                }

                if (task.valid()) 
                {
                    task();
                }
                std::unique_lock<std::mutex> lock(mutex_);
                if ( Free() )
                {
                    return;
                }
            }
        });
}

void ThreadPool::AddThread()
{
    auto thread = CreateThread();
    std::unique_lock<std::mutex> lock(mutex_);
    auto id = thread->get_id();
    workers_.insert({id, thread});
}

bool ThreadPool::Free()
{

    auto size = workers_.size();
    bool needFree = (mode_ == ThreadPoolMode::Min && size > minThreads_) ||
                   (mode_ == ThreadPoolMode::Auto && size > minThreads_ && tasks_.size() < size - 2);
    if ( !needFree )
    {
        return false;
    }
    
    auto id = std::this_thread::get_id();
    auto iter = workers_.find(id);
    if ( iter != workers_.end() )
    {
        auto& ptr = iter->second;
        idleWorkers_.push_back(ptr);
        workers_.erase(iter);
        ptr->detach();
        return true;
    }
    
    return false;
}
