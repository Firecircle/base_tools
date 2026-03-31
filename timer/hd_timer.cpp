#include "hd_timer.h"
#include <cassert>
#include <unistd.h>
#include <vector>
#include <iostream>

// ========== 成员函数定义 ==========

template <typename SchedulerType>
HDTimer<SchedulerType>::HDTimer()
    : timerFd_(-1)
    , epollFd_(-1)
    , stopped_(false)
{
    timerFd_ = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    epollFd_ = epoll_create1(EPOLL_CLOEXEC);
    assert(timerFd_ >= 0 && epollFd_ >= 0);

    struct epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = timerFd_;
    epoll_ctl(epollFd_, EPOLL_CTL_ADD, timerFd_, &ev);

    // 根据不同的调度器类型设置不同的tick间隔
    struct itimerspec ts{};
    ts.it_value.tv_nsec = 1; // 触发首次 tick
    
    if constexpr (std::is_same_v<SchedulerType, TimingWheel>) {
        // TimingWheel现在是两级实现，使用毫秒级tick（10ms）
        ts.it_interval.tv_sec = 0;
        ts.it_interval.tv_nsec = TimingWheel::GetTickIntervalMs() * 1'000'000LL;
    }
    else {
        // HeapScheduler 使用动态调度
        ts.it_interval.tv_sec = 0;
        ts.it_interval.tv_nsec = 0;  // 初始不设置周期
    }
    
    timerfd_settime(timerFd_, 0, &ts, nullptr);
    worker_ = std::thread(&HDTimer::RunEventLoop, this);
}

template <typename SchedulerType>
HDTimer<SchedulerType>::~HDTimer()
{
    Stop();
    if (timerFd_ >= 0)
    {
        close(timerFd_);
    }
    if (epollFd_ >= 0)
    {
        close(epollFd_);
    }
}

template <typename SchedulerType>
HDTimer<SchedulerType>& HDTimer<SchedulerType>::Instance()
{
    static HDTimer instance;
    return instance;
}

template <typename SchedulerType>
std::future<void> HDTimer<SchedulerType>::AddTask(
    std::function<void()>&& task,
    int intervalMs,
    int times,
    int delayMs)
{
    assert(intervalMs >= 0 && delayMs >= 0);
    auto promise = std::make_shared<std::promise<void>>();
    auto future = promise->get_future();

    std::function<void()> wrappedTask = [task = std::move(task)]() mutable
    {
        try
        {
            task();
        }
        catch (...)
        {
            // 可扩展：记录异常或设置 promise exception
        }
    };

    {
        std::lock_guard<std::mutex> lock(mutex_);
        scheduler_.AddTask(std::move(wrappedTask), intervalMs, times, delayMs);
    }

    Reschedule();
    return future;
}

template <typename SchedulerType>
void HDTimer<SchedulerType>::Stop()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        scheduler_.Stop();
    }
    stopped_.store(true);
    if (worker_.joinable())
    {
        // timerfd 不支持 write，用 timerfd_settime 设极短超时唤醒 epoll_wait
        struct itimerspec ts{};
        ts.it_value.tv_nsec = 1;
        timerfd_settime(timerFd_, 0, &ts, nullptr);
        worker_.join();
    }
}

template <typename SchedulerType>
void HDTimer<SchedulerType>::ClearTasks()
{
    {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return !executing_; }); // 等当前任务执行完
        scheduler_.Clear();
    }
    Reschedule();
}

template <typename SchedulerType>
void HDTimer<SchedulerType>::Restart()
{
    if (!stopped_.load())
    {
        return; // 已在运行，无需重启
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        scheduler_.Resume();
    }

    stopped_.store(false);

    // 重新对 timerFd 进行定时设置
    struct itimerspec ts{};
    ts.it_value.tv_nsec = 1; // 触发首次 tick
    if constexpr (std::is_same_v<SchedulerType, TimingWheel>)
    {
        ts.it_interval.tv_sec = 0;
        ts.it_interval.tv_nsec = TimingWheel::GetTickIntervalMs() * 1'000'000LL;
    }
    timerfd_settime(timerFd_, 0, &ts, nullptr);

    worker_ = std::thread(&HDTimer::RunEventLoop, this);
}

template <typename SchedulerType>
void HDTimer<SchedulerType>::RunEventLoop()
{
    std::vector<epoll_event> events(1);
    while (!stopped_.load())
    {
        int nfds = epoll_wait(epollFd_, events.data(), 1, -1);
        if (nfds > 0 && !stopped_.load())
        {
            OnTimerExpired();
        }
    }
}

template <typename SchedulerType>
void HDTimer<SchedulerType>::OnTimerExpired()
{
    uint64_t exp;
    ssize_t n = read(timerFd_, &exp, sizeof(exp));
    if (n != sizeof(exp))
    {
        return;
    }

    TimePoint now = Clock::now();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        executing_ = true;
        scheduler_.ProcessExpired(now);
        executing_ = false;
    }
    cv_.notify_all();

    Reschedule();
}

template <typename SchedulerType>
void HDTimer<SchedulerType>::Reschedule()
{
    if (stopped_.load())
    {
        return;
    }

    // TimingWheel（现在的两级实现）不需要外部reschedule，内部已处理
    if constexpr (std::is_same_v<SchedulerType, TimingWheel>)
    {
        return;
    }

    TimePoint nextTimeout;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        nextTimeout = scheduler_.GetNextTimeout();
    }

    struct itimerspec ts{};
    const bool hasPending = (nextTimeout.time_since_epoch().count() != 0);

    if (!hasPending)
    {
        ts.it_value.tv_sec = 0;
        ts.it_value.tv_nsec = 0;
    }
    else
    {
        TimePoint now = Clock::now();
        if (nextTimeout <= now)
        {
            ts.it_value.tv_sec = 0;
            ts.it_value.tv_nsec = 1;
        }
        else
        {
            auto delay = std::chrono::duration_cast<std::chrono::nanoseconds>(nextTimeout - now);
            ts.it_value.tv_sec = static_cast<time_t>(delay.count() / 1'000'000'000LL);
            ts.it_value.tv_nsec = static_cast<long>(delay.count() % 1'000'000'000LL);
        }
    }

    timerfd_settime(timerFd_, 0, &ts, nullptr);
}

// ========== 显式模板实例化（关键！）==========
template class HDTimer<HeapScheduler>;
template class HDTimer<TimingWheel>;