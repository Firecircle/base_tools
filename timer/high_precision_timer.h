#ifndef HIGH_PRECISION_TIMER_H
#define HIGH_PRECISION_TIMER_H

#include <atomic>
#include <chrono>
#include <functional>
#include <future>
#include <memory>
#include <thread>
#include <vector>
#include <array>
#include <mutex>
#include <climits>

#ifdef _WIN32
#include <windows.h>
class HighResTimerEnabler
{
public:
    HighResTimerEnabler()
    {
        timeBeginPeriod(1);
    }
    ~HighResTimerEnabler()
    {
        timeEndPeriod(1);
    }
};
#endif

class HighPrecisionTimer
{
public:
    using Clock = std::chrono::steady_clock;
    using TaskFunc = std::function<void()>;

    static HighPrecisionTimer& Instance();
    HighPrecisionTimer(const HighPrecisionTimer&) = delete;
    HighPrecisionTimer& operator=(const HighPrecisionTimer&) = delete;

    std::future<void> AddTask(TaskFunc task, int intervalMs = 0, int times = 1, int delayMs = 0);
    void Stop();
    
private:
    explicit HighPrecisionTimer(size_t maxTasks = 1000);
    ~HighPrecisionTimer();

private:
    static constexpr int kTickMs = 1;
    static constexpr size_t kSlots = 8192; // 8.192 seconds max delay

    struct Task
    {
        TaskFunc func;
        int interval;
        int remaining;
        std::shared_ptr<std::promise<void>> promise;
        void reset()
        {
            func = nullptr; promise.reset();
        }
    };

    const Clock::time_point startTime_;
    std::atomic<uint64_t> tickCount_{0};

    std::vector<Task> pool_;
    std::vector<bool> used_;
    std::vector<size_t> freeList_;
    mutable std::mutex poolMutex_;

    std::array<std::vector<size_t>, kSlots> wheel_;
    mutable std::mutex wheelMutex_;

    std::atomic<bool> stop_{false};
    std::thread worker_;

    size_t allocTask(const Task& t);
    void freeTask(size_t idx);
    void workerLoop();
    void executeTasks(std::vector<size_t>& tasks);
};

#endif