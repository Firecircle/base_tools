#include "single_threded_processor.h"

SingleThreadedProcessor::SingleThreadedProcessor()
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
                                                            return stopped_ || !tasks_.empty();
                                                        });
                                       if (stopped_)
                                       {
                                           return;
                                       }
                                       task = std::move(tasks_.front());
                                       tasks_.pop();
                                   }
                                   task();   
                               }                                                                       
                           });
}

SingleThreadedProcessor::~SingleThreadedProcessor()
{
    Stop();
}

CommonFut SingleThreadedProcessor::Enqueue( Task&& t )
{
    auto promise = std::make_shared<Promise>();
    auto future = promise->get_future();

    {
        std::unique_lock<std::mutex> lock(mutex_);
        if ( stopped_ )
        {
            promise->set_exception(
                std::make_exception_ptr(std::runtime_error("Processor stopped"))
            );
            return future;
        }

        tasks_.emplace([task = std::move(t), promise, this]()
                        {
                            if(stopped_)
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

size_t SingleThreadedProcessor::TaskCount()
{
    std::unique_lock<std::mutex> lock(mutex_);
    return tasks_.size();
}

void SingleThreadedProcessor::Stop()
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
    
    while(!tasks_.empty())
    {
        auto& task = tasks_.front();
        task();
        tasks_.pop();
    }
}
