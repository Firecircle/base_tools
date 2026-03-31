#pragma once
#include <vector>
#include <infi-common/basic/task.h>


class DivideConquerNativeTask
{
public:
    explicit DivideConquerNativeTask(Task&& t);
    ~DivideConquerNativeTask();
    
    DivideConquerNativeTask(DivideConquerNativeTask&& t) noexcept;
        
    Task TaskImpl() const;

    void AddChild(Task&& t);

    bool AddChild(std::shared_ptr<DivideConquerNativeTask> t);
    bool FindTask(std::shared_ptr<DivideConquerNativeTask> t);

    size_t ChildrenSize();

    std::shared_ptr<DivideConquerNativeTask> ChildAt(int i);
private:
    Task                                                    task_;
    std::vector<std::shared_ptr<DivideConquerNativeTask>>   children_;   
    
};

class DivideConquerTask 
{
public:
    explicit DivideConquerTask();

    ~DivideConquerTask();

    //线程池返回的future
    //future需要使用std::move进行传递
    void AddChild(CommonFut&& f);

    //设置执行完所有子任务后需要执行的任务
    void SetTask(Task&& t);

    void Clear();

    //作为一个任务也放到线程池中执行
    //也可以放到一个任务队列中作为一个任务
    void Run();

private:
    std::vector<CommonFut>          futures_;
    Task                            task_;
};

template<typename T>
class DivideConquerTaskPoster
{
public:
    explicit DivideConquerTaskPoster(std::shared_ptr<T> e);
    ~DivideConquerTaskPoster();

    auto Post(Task&& m, std::vector<CommonFut>& children);
    auto Post(Task&& m, std::vector<Task>& children);
    auto Post(std::shared_ptr<DivideConquerNativeTask> t);
    
private:
    std::shared_ptr<T>          executor_;
};



template<typename T>
DivideConquerTaskPoster<T>::DivideConquerTaskPoster(std::shared_ptr<T> e)
    : executor_(e)
{}

template<typename T>
DivideConquerTaskPoster<T>::~DivideConquerTaskPoster()
{}

template<typename T>
auto DivideConquerTaskPoster<T>::Post(Task&& m, std::vector<CommonFut>& children)
{
    auto dcTask = std::make_shared<DivideConquerTask>();
    for(auto& it : children)
    {
        dcTask->AddChild(std::move(it));
    }
    dcTask->SetTask(std::forward<Task>(m));
    return executor_->Enqueue([dcTask, this]()
        {
            dcTask->Run();
        });
}

template<typename T>
auto DivideConquerTaskPoster<T>::Post(Task&& m, std::vector<Task>& children)
{
    auto dcTask = std::make_shared<DivideConquerTask>();
    for(auto& it : children)
    {
        CommonFut f = executor_->Enqueue(std::forward<Task>(it));
        dcTask->AddChild(std::forward<CommonFut>(f));
    }
    dcTask->SetTask(std::forward<Task>(m));
    return executor_->Enqueue([dcTask, this]()
        {
            dcTask->Run();
        });
}

template<typename T>
auto DivideConquerTaskPoster<T>::Post(std::shared_ptr<DivideConquerNativeTask> t)
{
    if(nullptr == t)
    {
        auto promise = std::promise<void>();
        promise.set_exception(std::make_exception_ptr(
            std::runtime_error("Null task")
        ));
        return promise.get_future();
    }
    auto size = t->ChildrenSize();
    if(0 == size)
    {
        return executor_->Enqueue(t->TaskImpl());
    }
    std::vector<CommonFut> futs;
    for(decltype(size) i = 0; i < size; ++i)
    {
        auto nativeTask = t->ChildAt(i);
        if(nullptr == nativeTask)
        {
            continue;
        }
        futs.push_back(Post(nativeTask));
    }
    return Post(t->TaskImpl(), futs);
}
