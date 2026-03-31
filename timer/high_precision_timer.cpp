#include "high_precision_timer.h"
#include <stdexcept>
#include <algorithm>

HighPrecisionTimer &HighPrecisionTimer::Instance()
{
    // TODO: insert return statement here
    static HighPrecisionTimer instance;
    return instance;
}
HighPrecisionTimer::HighPrecisionTimer(size_t maxTasks)
    : startTime_(Clock::now())
    , pool_(maxTasks)
    , used_(maxTasks, false)
    , freeList_(maxTasks)
{
    for(size_t i = 0; i < maxTasks; ++i)
    {
        freeList_[i] = i;
    }
    worker_ = std::thread(&HighPrecisionTimer::workerLoop, this);
}

HighPrecisionTimer::~HighPrecisionTimer()
{
    Stop();
    if(worker_.joinable())
    {
        worker_.join();
    }
}

void HighPrecisionTimer::Stop()
{
    stop_.store(true, std::memory_order_relaxed);
}

size_t HighPrecisionTimer::allocTask(const Task& t)
{
    std::lock_guard<std::mutex> lock(poolMutex_);
    if(freeList_.empty())
    {
        throw std::runtime_error("Task pool exhausted");
    }
    size_t idx = freeList_.back();
    freeList_.pop_back();
    used_[idx] = true;
    pool_[idx] = t;
    return idx;
}

void HighPrecisionTimer::freeTask(size_t idx)
{
    std::lock_guard<std::mutex> lock(poolMutex_);
    if(idx < used_.size() && used_[idx])
    {
        pool_[idx].reset();
        used_[idx] = false;
        freeList_.push_back(idx);
    }
}

std::future<void> HighPrecisionTimer::AddTask(
    TaskFunc task, int intervalMs, int times, int delayMs)
{
    if(!task)
    {
        throw std::invalid_argument("Task is null");
    }

    auto prom = std::make_shared<std::promise<void>>();
    auto fut = prom->get_future();

    int delay = (delayMs > 0) ? delayMs : ((intervalMs > 0) ? intervalMs : 1);
    if(delay <= 0) delay = 1;
    int remain = (intervalMs == 0) ? 1 : times;

    Task t{std::move(task), intervalMs, remain, std::move(prom)};
    size_t idx = allocTask(t);

    // 基于绝对时间计算到期 tick
    auto now = Clock::now();
    auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime_).count();
    uint64_t currentTick = static_cast<uint64_t>(elapsedMs / kTickMs);
    uint64_t delayTicks = static_cast<uint64_t>((delay + kTickMs - 1) / kTickMs);
    uint64_t expiryTick = currentTick + delayTicks;

    if(delayTicks >= kSlots)
    {
        expiryTick = currentTick + kSlots - 1; // 截断
    }

    {
        std::lock_guard<std::mutex> lock(wheelMutex_);
        size_t slot = expiryTick % kSlots;
        wheel_[slot].push_back(idx);
    }

    return fut;
}

void HighPrecisionTimer::executeTasks(std::vector<size_t>& tasks)
{
    for(size_t idx : tasks)
    {
        if(stop_.load(std::memory_order_relaxed))
        {
            freeTask(idx);
            continue;
        }

        Task* t = &pool_[idx];
        bool needResched = (t->interval > 0) && (t->remaining != 0);
        Task nextTask;
        if(needResched)
        {
            nextTask = *t;
            nextTask.remaining = (t->remaining == -1) ? -1 : (t->remaining - 1);
        }

        try
        {
            if(t->func) t->func();
            if(t->promise) t->promise->set_value();
        }
        catch(...)
        {
            if(t->promise)
            {
                t->promise->set_exception(std::current_exception());
            }
        }

        freeTask(idx);

        if(needResched)
        {
            int nextDelay = nextTask.interval > 0 ? nextTask.interval : 1;
            AddTask(std::move(nextTask.func), nextTask.interval, nextTask.remaining, nextDelay);
        }
    }
    tasks.clear();
}

void HighPrecisionTimer::workerLoop()
{
    using namespace std::chrono;

    while(!stop_.load(std::memory_order_relaxed))
    {
        uint64_t currentTick = tickCount_.fetch_add(1, std::memory_order_relaxed) + 1;
        auto targetTime = startTime_ + milliseconds(currentTick * kTickMs);

        // 自适应等待：长 sleep + 短忙等
        auto now = Clock::now();
        if(now < targetTime)
        {
            auto waitDur = targetTime - now;
            if(waitDur > milliseconds(2))
            {
                std::this_thread::sleep_until(targetTime);
            }
            else
            {
                while(Clock::now() < targetTime)
                {
                    std::this_thread::yield();
                }
            }
        }

        // 执行任务
        size_t slot = currentTick % kSlots;
        std::vector<size_t> toRun;
        {
            std::lock_guard<std::mutex> lock(wheelMutex_);
            if(!wheel_[slot].empty())
            {
                toRun.swap(wheel_[slot]);
            }
        }

        if(!toRun.empty())
        {
            executeTasks(toRun);
        }
    }

    // Cleanup
    std::lock_guard<std::mutex> lock(wheelMutex_);
    for(auto& bucket : wheel_)
    {
        bucket.clear();
    }
}


