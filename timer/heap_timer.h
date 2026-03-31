#pragma once
#include <memory>
#include <chrono>
#include <mutex>
#include <tuple>
#include <future>

#include <infi-common/basic/task.h>
#include "priority_task_queue.h"

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

class HeapTimerTask : public PriorTask<TimePoint>
{
public:
    HeapTimerTask(
        TimePoint&& t,
        Task&& task,
        int interval,
        std::shared_ptr<std::promise<void>> promise,
        int times = 1 );

    void UpdateExecuteTime(TimePoint&& t);

    void Execute();
    
    bool IsEnd() const;

private:
    int                                 totalTimes_ = 0;
    std::chrono::milliseconds           interval_{0};
    std::shared_ptr<std::promise<void>> promise_; 
    
};

class HeapTimerTaskMaker
{
public:
    static std::shared_ptr<HeapTimerTask> MakeTask(Task&& task,
                                                   int interval,
                                                   std::shared_ptr<std::promise<void>> promise,
                                                   int times = 1,
                                                   int delay = 0);
};

class HeapTimer
{
public:
    static HeapTimer& Instance();

    std::future<void> AddTask(
        Task&& task,
        int interval,
        int times = 1,
        int delay = 0);
    std::vector<std::future<void>> AddTasks(std::vector<std::tuple<Task, int, int, int>> tasks);

    void Stop();

private:
    HeapTimer();
    ~HeapTimer();
    void InsertTask(std::shared_ptr<HeapTimerTask> task);

private:
    std::mutex                              mutex_;
    std::condition_variable                 condition_;
    PriorityTaskMinQueue<TimePoint>         queue_;
    bool                                    stopped_ = false;
    const int                               defaultInterval_ = 5000; //ms
    std::thread                             worker_;

};

