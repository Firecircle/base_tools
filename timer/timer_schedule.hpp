#pragma once

#include <vector>
#include <unordered_map>
#include <chrono>
#include <functional>
#include <future>
#include <memory>

using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Milliseconds = std::chrono::milliseconds;

struct TaskEntry
{
    size_t                                  id_;
    std::function<void()>                   task_;
    int                                     intervalMs_;
    int                                     totalTimes_; // -1 for infinite
    std::shared_ptr<std::promise<void>>     completionPromise_;
    TimePoint                               expireTime_;
    int                                     remainingTicks_;

    TaskEntry()
        : id_(0)
        , intervalMs_(0)
        , totalTimes_(0)
        , remainingTicks_(0)
    {
    }
};

// ------------------ HeapScheduler (Updatable Binary Min-Heap) ------------------
class HeapScheduler
{
private:
    static constexpr size_t INITIAL_CAPACITY_ = 1024;

    std::vector<TaskEntry> heap_;
    std::unordered_map<size_t, size_t> idToIndex_;
    size_t nextId_;
    bool stopped_;

    void SiftUp(size_t idx)
    {
        while (idx > 0)
        {
            size_t parent = (idx - 1) / 2;
            if (heap_[parent].expireTime_ <= heap_[idx].expireTime_)
            {
                break;
            }
            SwapHeapElements(parent, idx);
            idx = parent;
        }
    }

    void SiftDown(size_t idx)
    {
        size_t n = heap_.size();
        while (true)
        {
            size_t left = 2 * idx + 1;
            size_t right = 2 * idx + 2;
            size_t smallest = idx;

            if (left < n && heap_[left].expireTime_ < heap_[smallest].expireTime_)
            {
                smallest = left;
            }
            if (right < n && heap_[right].expireTime_ < heap_[smallest].expireTime_)
            {
                smallest = right;
            }

            if (smallest == idx)
            {
                break;
            }

            SwapHeapElements(idx, smallest);
            idx = smallest;
        }
    }

    void SwapHeapElements(size_t i, size_t j)
    {
        if (i == j)
        {
            return;
        }
        std::swap(heap_[i], heap_[j]);
        idToIndex_[heap_[i].id_] = i;
        idToIndex_[heap_[j].id_] = j;
    }

    void RemoveAt(size_t idx)
    {
        if (idx >= heap_.size())
        {
            return;
        }

        size_t removedId = heap_[idx].id_;
        size_t lastIdx = heap_.size() - 1;

        if (idx != lastIdx)
        {
            heap_[idx] = std::move(heap_[lastIdx]);
            idToIndex_[heap_[idx].id_] = idx;
        }

        heap_.pop_back();
        idToIndex_.erase(removedId);

        if (idx < heap_.size())
        {
            if (idx > 0 && heap_[idx].expireTime_ < heap_[(idx - 1) / 2].expireTime_)
            {
                SiftUp(idx);
            }
            else
            {
                SiftDown(idx);
            }
        }
    }

public:
    HeapScheduler()
        : nextId_(0)
        , stopped_(false)
    {
        heap_.reserve(INITIAL_CAPACITY_);
        idToIndex_.reserve(INITIAL_CAPACITY_);
    }

    size_t AddTask(std::function<void()>&& task, int intervalMs, int times, int delayMs)
    {
        if (stopped_)
        {
            return 0;
        }

        TaskEntry entry;
        entry.id_ = nextId_++;
        entry.task_ = std::move(task);
        entry.intervalMs_ = intervalMs;
        entry.totalTimes_ = times;
        entry.expireTime_ = Clock::now() + Milliseconds(delayMs);

        heap_.push_back(std::move(entry));
        size_t idx = heap_.size() - 1;
        idToIndex_[heap_.back().id_] = idx;
        SiftUp(idx);

        return heap_.back().id_;
    }

    void ProcessExpired(TimePoint now)
    {
        if (stopped_)
        {
            return;
        }

        std::vector<TaskEntry> toReschedule;
        toReschedule.reserve(8); // heuristic

        while (!heap_.empty() && heap_.front().expireTime_ <= now)
        {
            TaskEntry top = std::move(heap_.front());
            RemoveAt(0);

            bool willReschedule = false;
            if (top.totalTimes_ != 0 && (top.totalTimes_ == -1 || top.totalTimes_ > 0))
            {
                try
                {
                    top.task_();
                }
                catch (...)
                {
                    if (top.completionPromise_)
                    {
                        top.completionPromise_->set_exception(std::current_exception());
                    }
                    continue;
                }

                if (top.totalTimes_ != -1)
                {
                    top.totalTimes_--;
                }

                if (top.totalTimes_ == -1 || top.totalTimes_ > 0)
                {
                    top.expireTime_ += Milliseconds(top.intervalMs_);
                    toReschedule.push_back(std::move(top));
                    willReschedule = true;
                }
            }

            if (!willReschedule && top.completionPromise_)
            {
                top.completionPromise_->set_value();
            }
        }

        for (auto& entry : toReschedule)
        {
            heap_.push_back(std::move(entry));
            size_t idx = heap_.size() - 1;
            idToIndex_[heap_.back().id_] = idx;
            SiftUp(idx);
        }
    }

    TimePoint GetNextTimeout() const
    {
        if (heap_.empty())
        {
            return TimePoint{};
        }
        return heap_.front().expireTime_;
    }

    void Stop()
    {
        stopped_ = true;
    }

    void Cancel(size_t id)
    {
        auto it = idToIndex_.find(id);
        if (it != idToIndex_.end())
        {
            RemoveAt(it->second);
        }
    }

    void Clear()
    {
        heap_.clear();
        idToIndex_.clear();
    }

    void Resume()
    {
        stopped_ = false;
    }
};

// ------------------ TimingWheel (两级时间轮) ------------------
class TimingWheel
{
private:
    // 第一级：秒级时间轮 (处理 >= 1000ms 的任务)
    static constexpr int FIRST_LEVEL_WHEEL_SIZE_ = 60;    // 60个槽位
    static constexpr int FIRST_LEVEL_TICK_MS_ = 1000;     // 每个tick代表1秒
    
    // 第二级：毫秒级时间轮 (处理 < 1000ms 的任务)  
    static constexpr int SECOND_LEVEL_WHEEL_SIZE_ = 100;  // 100个槽位
    static constexpr int SECOND_LEVEL_TICK_MS_ = 10;      // 每个tick代表10ms
    
    static constexpr size_t BUCKET_RESERVE_ = 16;

    std::vector<std::vector<TaskEntry>> firstLevelWheel_;   // 秒级轮
    std::vector<std::vector<TaskEntry>> secondLevelWheel_;  // 毫秒级轮
    
    size_t firstLevelCurrentSlot_;
    size_t secondLevelCurrentSlot_;
    size_t nextId_;
    bool stopped_;

    struct TickInfo {
        int level;
        int ticks;
        size_t targetSlot;
    };
    
    // 计算延迟应该放在哪一级时间轮
    TickInfo CalculateTicksAndLevel(int ms) const {
        TickInfo info;
        
        if (ms >= 1000) {
            info.level = 1;
            info.ticks = (ms + FIRST_LEVEL_TICK_MS_ - 1) / FIRST_LEVEL_TICK_MS_;
            info.targetSlot = (firstLevelCurrentSlot_ + info.ticks) % FIRST_LEVEL_WHEEL_SIZE_;
        } else {
            info.level = 2;
            info.ticks = (ms + SECOND_LEVEL_TICK_MS_ - 1) / SECOND_LEVEL_TICK_MS_;
            info.targetSlot = (secondLevelCurrentSlot_ + info.ticks) % SECOND_LEVEL_WHEEL_SIZE_;
        }
        
        return info;
    }

public:
    TimingWheel()
        : firstLevelCurrentSlot_(0)
        , secondLevelCurrentSlot_(0)
        , nextId_(0)
        , stopped_(false)
    {
        firstLevelWheel_.resize(FIRST_LEVEL_WHEEL_SIZE_);
        secondLevelWheel_.resize(SECOND_LEVEL_WHEEL_SIZE_);
        
        for (auto& bucket : firstLevelWheel_) {
            bucket.reserve(BUCKET_RESERVE_);
        }
        for (auto& bucket : secondLevelWheel_) {
            bucket.reserve(BUCKET_RESERVE_);
        }
    }

    // 添加这个函数以兼容HDTimer的调用
    static constexpr int GetTickIntervalMs() {
        return SECOND_LEVEL_TICK_MS_;
    }

    static constexpr int GetFirstLevelTickIntervalMs() {
        return FIRST_LEVEL_TICK_MS_;
    }
    
    static constexpr int GetSecondLevelTickIntervalMs() {
        return SECOND_LEVEL_TICK_MS_;
    }

    size_t AddTask(std::function<void()>&& task, int intervalMs, int times, int delayMs)
    {
        if (stopped_) {
            return 0;
        }
        
        // 计算初始延迟应该放在哪一级
        TickInfo delayInfo = CalculateTicksAndLevel(delayMs);
        TaskEntry entry;
        entry.id_ = nextId_++;
        entry.task_ = std::move(task);
        entry.intervalMs_ = intervalMs;
        entry.totalTimes_ = times;
        entry.remainingTicks_ = delayInfo.ticks;

        // 根据延迟时间决定放置在哪一级时间轮
        if (delayInfo.level == 1) {
            firstLevelWheel_[delayInfo.targetSlot].push_back(std::move(entry));
        } else {
            secondLevelWheel_[delayInfo.targetSlot].push_back(std::move(entry));
        }
        
        return entry.id_;
    }

    // 函数签名必须接受TimePoint参数以与HDTimer保持一致
    void ProcessExpired(TimePoint /*now*/)
    {
        if (stopped_) {
            return;
        }
        
        // 处理毫秒级时间轮（高频）
        ProcessSecondLevel();
        
        // 每100个毫秒tick处理一次秒级时间轮（低频）
        if (secondLevelCurrentSlot_ % 100 == 0) {
            ProcessFirstLevel();
        }
        
        // 更新槽位
        secondLevelCurrentSlot_ = (secondLevelCurrentSlot_ + 1) % SECOND_LEVEL_WHEEL_SIZE_;
        if (secondLevelCurrentSlot_ == 0) {
            firstLevelCurrentSlot_ = (firstLevelCurrentSlot_ + 1) % FIRST_LEVEL_WHEEL_SIZE_;
        }
    }

private:
    void ProcessSecondLevel() {
        auto& bucket = secondLevelWheel_[secondLevelCurrentSlot_];
        
        for (auto it = bucket.begin(); it != bucket.end();) {
            TaskEntry entry = std::move(*it);
            it = bucket.erase(it);

            bool willReschedule = false;
            if (entry.totalTimes_ != 0 && (entry.totalTimes_ == -1 || entry.totalTimes_ > 0)) {
                try {
                    entry.task_();
                } catch (...) {
                    if (entry.completionPromise_) {
                        entry.completionPromise_->set_exception(std::current_exception());
                    }
                    continue;
                }

                if (entry.totalTimes_ != -1) {
                    entry.totalTimes_--;
                }

                if (entry.totalTimes_ == -1 || entry.totalTimes_ > 0) {
                    // 重新调度：根据intervalMs决定放哪一级
                    TickInfo intervalInfo = CalculateTicksAndLevel(entry.intervalMs_);
                    entry.remainingTicks_ = intervalInfo.ticks;
                    
                    if (intervalInfo.level == 1) {
                        firstLevelWheel_[intervalInfo.targetSlot].push_back(std::move(entry));
                    } else {
                        secondLevelWheel_[intervalInfo.targetSlot].push_back(std::move(entry));
                    }
                    willReschedule = true;
                }
            }

            if (!willReschedule && entry.completionPromise_) {
                entry.completionPromise_->set_value();
            }
        }
    }

    void ProcessFirstLevel() {
        auto& bucket = firstLevelWheel_[firstLevelCurrentSlot_];
        
        for (auto it = bucket.begin(); it != bucket.end();) {
            TaskEntry entry = std::move(*it);
            it = bucket.erase(it);

            bool willReschedule = false;
            if (entry.totalTimes_ != 0 && (entry.totalTimes_ == -1 || entry.totalTimes_ > 0)) {
                try {
                    entry.task_();
                } catch (...) {
                    if (entry.completionPromise_) {
                        entry.completionPromise_->set_exception(std::current_exception());
                    }
                    continue;
                }

                if (entry.totalTimes_ != -1) {
                    entry.totalTimes_--;
                }

                if (entry.totalTimes_ == -1 || entry.totalTimes_ > 0) {
                    // 重新调度：根据intervalMs决定放哪一级
                    TickInfo intervalInfo = CalculateTicksAndLevel(entry.intervalMs_);
                    entry.remainingTicks_ = intervalInfo.ticks;
                    
                    if (intervalInfo.level == 1) {
                        firstLevelWheel_[intervalInfo.targetSlot].push_back(std::move(entry));
                    } else {
                        secondLevelWheel_[intervalInfo.targetSlot].push_back(std::move(entry));
                    }
                    willReschedule = true;
                }
            }

            if (!willReschedule && entry.completionPromise_) {
                entry.completionPromise_->set_value();
            }
        }
    }

public:
    TimePoint GetNextTimeout() const
    {
        // 返回毫秒级时间轮的下一个超时时间
        return Clock::now() + Milliseconds(SECOND_LEVEL_TICK_MS_);
    }

    void Stop()
    {
        stopped_ = true;
    }

    void Clear()
    {
        for (auto& bucket : firstLevelWheel_) {
            bucket.clear();
        }
        for (auto& bucket : secondLevelWheel_) {
            bucket.clear();
        }
    }

    void Resume()
    {
        stopped_ = false;
    }
};

