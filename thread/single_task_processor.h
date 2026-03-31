#pragma once
#include <mutex>
#include <atomic>
#include <infi-common/basic/task.h>

class SingleTaskProcessor
{
public:
    explicit SingleTaskProcessor();
    ~SingleTaskProcessor();

    // ͨ�� BaseTaskQueue �̳�
    CommonFut Enqueue( Task&& t );

    void Stop();
private:
    std::mutex                  mutex_;
    std::condition_variable     condition_;
    TaskPkg                     task_; 
    std::atomic_bool            stopped_ = false;
    std::atomic_bool            cancel_ = false;
    std::thread                 worker_; 
};