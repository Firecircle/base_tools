#pragma once
#include "spin_lock.h"
#include "thread_pool_group.h"
#include "single_task_processor.h"
#include "single_threded_processor.h"
#include "task_poster.h"

//高优先任务线程池
using PriorityTaskPoster = TaskPoster<ThreadPoolGroup>;
using PriorityTaskPosterPtr = std::shared_ptr<PriorityTaskPoster>;

//普通任务线程池
using CommonTaskPoster = TaskPoster<ThreadPool>;
using CommonTaskPosterPtr = std::shared_ptr<CommonTaskPoster>;

//专用线程池
using PoolTaskPoster = TaskPoster<ThreadPool>;
using PoolTaskPosterPtr = std::shared_ptr<PoolTaskPoster>;

//专用线程
using ThreadTaskPoster = TaskPoster<SingleThreadedProcessor>;
using ThreadTaskPosterPtr = std::shared_ptr<ThreadTaskPoster>;

//独占任务线程
using SingleTaskPoster = TaskPoster<SingleTaskProcessor>;
using SingleTaskPosterPtr = std::shared_ptr<SingleTaskPoster>;

class ThreadPoolManager
{
public:
    static ThreadPoolManager& Instance();
    void SetParam(
        int maxSingleProcessorSize = 20,
        int maxExclusivePoolSize = 20,
        int minExclusivePoolThreads = 2,
        int maxExclusivePoolThreads = 6,
        int minPriorityExecutorThreads = 4,
        int maxPriorityExecutorThreads = 10,
        int maxPriorityExecutorPools = 8,
        int maxPriorityExecutorQueueSize = 20,
        int minCommonExecutorThreads = 4,
        int maxCommonExecutorThreads = 10
    );

    SingleTaskPosterPtr ApplyForSingleTask();

    ThreadTaskPosterPtr ApplyForSingleThreadedTask();

    PoolTaskPosterPtr ApplyForSinglePoolTask();

    PriorityTaskPosterPtr ApplyForPriorityTask();

    CommonTaskPosterPtr ApplyForCommonTask();
private:
    ThreadPoolManager() = default;
    ~ThreadPoolManager() = default;
private:
    SpinLock                                            lock_;
    ////std::list<std::shared_ptr<SingleTaskProcessor>>     singleTaskExecutors_;
    ////std::list<std::shared_ptr<SingleThreadedProcessor>> exculsiveThreadExecutors_;
    ////std::list<std::shared_ptr<ThreadPool>>              exclusiveExecutors_;
    std::shared_ptr<ThreadPoolGroup>                    priorityExecutor_{nullptr};
    std::shared_ptr<ThreadPool>                         commonExecutor_{nullptr};
    
    //singleTaskExecutors_ exculsiveThreadExecutors_
    int                                                 maxSingleProcessorSize_; 

    //exclusiveExecutors_
    int                                                 maxExclusivePoolSize_;
    int                                                 minExclusivePoolThreads_;
    int                                                 maxExclusivePoolThreads_;

    //priorityExecutor_
    int                                                 minPriorityExecutorThreads_;
    int                                                 maxPriorityExecutorThreads_;
    int                                                 maxPriorityExecutorPools_;
    int                                                 maxPriorityExecutorQueueSize_;

    //commonExecutor_
    int                                                 minCommonExecutorThreads_;
    int                                                 maxCommonExecutorThreads_;
};

