#include "single_task_processor.h"

SingleTaskProcessor::SingleTaskProcessor()
{
    worker_ = std::thread( [this]()
                           {    
                               while (true)
                               {
                                   TaskPkg task;
                                   {
                                       std::unique_lock<std::mutex> lock(mutex_);

                                       if (stopped_)
                                       {
                                           return;
                                       }
                                       condition_.wait( lock, [this]()
                                                        {
                                                            return stopped_ || task_.valid();
                                                        });
                                       if (!task_.valid())
                                       {
                                           continue;
                                       }
                                       task = std::move(task_);
                                      
                                   }
                                   task();   
                               }                                                                       
                           });
}

SingleTaskProcessor::~SingleTaskProcessor()
{
    Stop();
    
}

CommonFut SingleTaskProcessor::Enqueue( Task&& t )
{
    // 创建一个 promise 用于关联 future
    auto promise = std::make_shared<Promise>();
    auto future = promise->get_future();

    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (stopped_) 
        {
            // 已停止：设置异常
            promise->set_exception(
                std::make_exception_ptr(std::runtime_error("Processor stopped"))
            );
            return future;
        }

        if(task_.valid())
        {
            cancel_ = true;
            task_();
            cancel_ = false;
        }

        // 包装原始任务：执行后设置 promise 状态
        task_ = std::packaged_task<void()>(
            [this, task = std::move(t), promise]()
            {
                if(cancel_)
                {
                    promise->set_value();
                    return;
                }
                try {
                    task();                     // 执行原始任务
                    promise->set_value();       // 成功：设置值
                } catch (...) {
                    promise->set_exception(     // 捕获异常并传递
                                            std::current_exception()
                    );
                }
            });
    }
    condition_.notify_one();
    return future;
}

void SingleTaskProcessor::Stop()
{
    {
        std::unique_lock<std::mutex> lock(mutex_);
        stopped_ = true;
    }
    condition_.notify_one();
    if(worker_.joinable())
    {
        worker_.join();
    }
    if(task_.valid())
    {
        cancel_ = true;
        auto task = std::move(task_);
        task();
        cancel_ = false;
    }
}
