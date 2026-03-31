#pragma once
#include <infi-common/basic/task.h>

//析构添加归还机制
template <typename T>
class TaskPoster
{
public:
    explicit TaskPoster(std::shared_ptr<T> t);
    
    ~TaskPoster() = default;

    TaskPoster(const TaskPoster& other) = default;


    TaskPoster& operator=(const TaskPoster& other) = default;

    TaskPoster(TaskPoster&& other) noexcept = default;

    TaskPoster& operator=(TaskPoster&& other) noexcept = default;
    

    CommonFut Enqueue( Task&& t );

private:
    std::shared_ptr<T>              executor_;

};

