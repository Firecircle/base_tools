#pragma once
#include <mutex>
#include <queue>
#include <atomic>
#include <condition_variable>

#include <infi-common/basic/task.h>

class SingleThreadedProcessor
{
public:
    explicit SingleThreadedProcessor();
    ~SingleThreadedProcessor();

    CommonFut Enqueue( Task&& t );

    size_t TaskCount();

    void Stop();
private:
    std::mutex                  mutex_;
    std::condition_variable     condition_;
    std::queue<TaskPkg>         tasks_; 
    std::atomic_bool            stopped_{false};
    std::thread                 worker_; 
};