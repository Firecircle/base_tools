#include "heap_timer.h"

HeapTimerTask::HeapTimerTask( 
    TimePoint&& t, 
    Task&& task, 
    int interval, 
    std::shared_ptr<std::promise<void>> promise,
    int times )
    : PriorTask<TimePoint>(std::forward<TimePoint>(t), std::forward<Task>(task))
    , totalTimes_(times)
    , interval_(std::chrono::milliseconds(interval))
    , promise_(promise) // 支持future
{}

void HeapTimerTask::UpdateExecuteTime( TimePoint && t )
{
    priority_ = std::forward<TimePoint>(t);
}

void HeapTimerTask::Execute()
{
    if (totalTimes_ != 0 &&(
        totalTimes_ == -1 ||
        totalTimes_-- > 0)) 
    {
        try {
            task_();  // 执行任务

            // 如果有关联的promise则在第一次执行后设置值
            if (nullptr != promise_) 
            {
                promise_->set_value();
                promise_ = nullptr;
            }
        } catch (...) 
        {
            // 如果有异常则设置到promise
            if (nullptr != promise_) 
            {
                promise_->set_exception(std::current_exception());
                promise_ = nullptr;
            }
        }

        // 计算下一次执行时间（原逻辑加法）
        priority_ += interval_;
    } else if (promise_) {
        // 如果任务已结束则设置promise值
        promise_->set_value();
    }
}

bool HeapTimerTask::IsEnd() const
{
    return totalTimes_ == 0;
}

std::shared_ptr<HeapTimerTask> HeapTimerTaskMaker::MakeTask( Task&& task, 
                                                             int interval, 
                                                             std::shared_ptr<std::promise<void>> promise,
                                                             int times, 
                                                             int delay )
{
    auto now = Clock::now();
    return std::make_shared<HeapTimerTask>(now + std::chrono::milliseconds(interval + delay),
                                            std::forward<Task>(task), 
                                            interval, promise, times);
}

HeapTimer::HeapTimer()
{
    worker_ = std::thread
    ([this]()
      {
          while (true)
          {
              std::unique_lock<std::mutex> lock(mutex_);
              if (stopped_)
              {
                  return;
              }

              if (queue_.Empty())
              {
                  condition_.wait(lock, [this]()
                                       {
                                           return stopped_ || !queue_.Empty();
                                       });
                  continue;
              }
              
              auto task = std::static_pointer_cast<HeapTimerTask>(queue_.Top());
              if (nullptr == task)
              {
                  queue_.Pop();
                  continue;
              }
              
              auto nextTime = task->Priority();
              auto now = Clock::now();
              
              if (now >= nextTime) 
              {  
                  // 执行任务
                  task->Execute();
                  queue_.Pop();

                  // 如果任务未结束则重新加入队列
                  if (!task->IsEnd()) 
                  {
                      queue_.Push(task);
                      // 重新排序，因为任务时间可能已更新
                      continue;
                  }
              } 
              else 
              {
                  // 等待到任务到期时间或被新任务唤醒
                  condition_.wait_until(lock, nextTime,
                                        [this]()
                                        {
                                            return stopped_ || !queue_.Empty();
                                        });
              }
          }
      });
}

HeapTimer::~HeapTimer()
{
    Stop();
    worker_.join();
}

HeapTimer& HeapTimer::Instance()
{
    // TODO: 在此处插入 return 语句
    static HeapTimer timer;
    return timer;
}

std::future<void> HeapTimer::AddTask(
    Task&& task, 
    int interval,
    int times,
    int delay )
{
    // 创建promise和future
    auto promise = std::make_shared<std::promise<void>>();
    auto future = promise->get_future();
    auto hTask = HeapTimerTaskMaker::MakeTask(std::forward<Task>(task),
                                               interval, promise, times, delay);
    InsertTask( hTask );
    return future;
}

std::vector<std::future<void>> HeapTimer::AddTasks( std::vector<std::tuple<Task, int, int, int>> tasks )
{
    std::unique_lock<std::mutex> lock(mutex_);
    TimePoint currentTop = queue_.Empty() ? TimePoint::max() : queue_.Top()->Priority();
    bool needNotify = false;

    std::vector<std::future<void>> futures;
    futures.reserve(tasks.size());

    for (auto& t : tasks) {
        // 从元组中提取元素，注意使用移动
        Task task = std::move(std::get<0>(t));
        int interval = std::get<1>(t);
        int times = std::get<2>(t);
        int delay = std::get<3>(t);

        auto promise = std::make_shared<std::promise<void>>();
        futures.push_back(promise->get_future());
        auto hTask = HeapTimerTaskMaker::MakeTask(std::move(task), interval, promise, times, delay);
        if (hTask->Priority() < currentTop) 
        {
            currentTop = hTask->Priority();
            needNotify = true; // 需要通知，因为新任务可能成为新的顶部
        }
        
        queue_.Push(hTask);
        
    }
    if (needNotify) 
    {
        condition_.notify_one();
    }
    return futures;
}

void HeapTimer::Stop()
{
    std::unique_lock<std::mutex> lock(mutex_);
    stopped_ = true;
    condition_.notify_one();
}

void HeapTimer::InsertTask( std::shared_ptr<HeapTimerTask> task )
{
    std::unique_lock<std::mutex> lock(mutex_);
    bool needNotify = queue_.Empty() || task->Priority() < queue_.Top()->Priority();
    queue_.Push(task);
    if (needNotify)
    {
        condition_.notify_one();
    }  
}