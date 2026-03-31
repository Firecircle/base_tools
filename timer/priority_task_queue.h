#pragma once

//#include <iostream>
#include <queue>
#include <vector>

#include <infi-common/basic/task.h>
 

template<typename T>
class PriorTask 
{
public:
    PriorTask(T&& priority,
              Task&& task);

    void Execute();  

    const T& Priority() const 
    {
        return priority_; 
    }  
    
    Task&& TaskImpl();

protected:
    T           priority_;               
    Task        task_;           
};


template<typename T>
class MinHeapComparator
{
public:
    bool operator()(const std::shared_ptr<PriorTask<T>>& a, 
                    const std::shared_ptr<PriorTask<T>>& b) const;
};

template<typename T>
class MaxHeapComparator 
{
public:
    bool operator()( const std::shared_ptr<PriorTask<T>>& a, 
                     const std::shared_ptr<PriorTask<T>>& b) const;
};

template<typename T, typename C>
class PriorityTaskQueue
{
public:

    void Push(T&& priority,
              Task&& task);

    void Push(std::shared_ptr<PriorTask<T>> task);

    void Pop();
    
    std::shared_ptr<PriorTask<T>> Top();

    size_t Size() const;

    bool Empty() const;

private:
    std::priority_queue<std::shared_ptr<PriorTask<T>>, 
                        std::vector<std::shared_ptr<PriorTask<T>>>, 
                        C>                                      queue_;  
};

template<typename T>
using PriorityTaskMinQueue = PriorityTaskQueue<T, MinHeapComparator<T>>;

template<typename T>
using PriorityTaskMaxQueue = PriorityTaskQueue<T, MaxHeapComparator<T>>;


