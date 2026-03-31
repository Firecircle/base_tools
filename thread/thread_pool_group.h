#pragma once
#include <string>
#include "thread_pool.h"

// 在任务中不能调用线程池相关组件
// 高优先级线程池组管理
class ThreadPoolGroup {
public:
    ThreadPoolGroup( size_t minThreads, 
                     size_t maxThreads, 
                     size_t maxPools, 
                     size_t queueThreshold);
    

    ~ThreadPoolGroup();

    CommonFut Enqueue(Task&& task);

    size_t PoolCount();

    bool ReducePoolCount();

    void SetHighLevel();
    void SetAutoLevel();
    void SetLowLevel();

    size_t TotalThreads();
  

    size_t TotalTasks();

private:
    std::shared_ptr<ThreadPool> CreateNewPool();

private:
    size_t                                      minThreads_;
    size_t                                      maxThreads_;
    size_t                                      maxPools_;
    size_t                                      queueThreshold_;

    std::mutex                                  mutex_;
    std::vector<std::shared_ptr<ThreadPool>>    pools_;
};