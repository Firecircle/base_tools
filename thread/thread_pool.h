#pragma once
#include <list>
#include <map>
#include <queue>
#include <mutex>
#include <atomic>

#include <infi-common/basic/task.h>



enum class ThreadPoolMode
{
    Auto = 0,
    Max = 1,
    Min = 2
};

class ThreadPool 
{
public:
    explicit ThreadPool(size_t minThreads, 
                        size_t maxThreads,
                        ThreadPoolMode mode = ThreadPoolMode::Auto);
    

    ~ThreadPool();
    
    void SetHighMode();

    void SetLowMode();

    void SetAutoMode();

    size_t TaskCount();

    size_t WorkersCount();

    float LoadLine();
    
    
    CommonFut Enqueue(Task&& t);

    void Stop();

private:
    ThreadPtr CreateThread();
    void AddThread();
    bool Free();

private:
    std::map<ThreadId, ThreadPtr>       workers_;
    std::list<ThreadPtr>                idleWorkers_;
    std::queue<TaskPkg>                 tasks_;

    std::mutex                          mutex_;
    std::condition_variable             condition_;

    size_t                              minThreads_;
    size_t                              maxThreads_;

    std::atomic<bool>                   stop_ {false};
    ThreadPoolMode                      mode_;
};