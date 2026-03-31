#pragma once

#include <sys/timerfd.h>
#include <sys/epoll.h>
#include <functional>
#include <future>
#include <atomic>
#include <mutex>
#include <thread>

#include "timer_schedule.hpp"

template <typename SchedulerType>
class HDTimer
{
public:
    HDTimer();
    ~HDTimer();

    HDTimer(const HDTimer&) = delete;
    HDTimer& operator=(const HDTimer&) = delete;

    static HDTimer& Instance();

    std::future<void> AddTask(std::function<void()>&& task, int intervalMs, int times = 1, int delayMs = 0);
    void Stop();
    void ClearTasks();
    void Restart();

private:
    void RunEventLoop();
    void OnTimerExpired();
    void Reschedule();

    int timerFd_;
    int epollFd_;
    std::thread worker_;
    std::atomic<bool> stopped_;
    SchedulerType scheduler_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool executing_ = false;
};

// 类型别名（方便使用）
using HDHeapTimer = HDTimer<HeapScheduler>;
using HDTimingWheel = HDTimer<TimingWheel>;

