#include "spin_lock.h"

void SpinLock::Lock()
{
    while (flag.test_and_set(std::memory_order_acquire));
}

bool SpinLock::TryLock()
{
    return !flag.test_and_set(std::memory_order_acquire);
}

void SpinLock::Unlock()
{
    flag.clear(std::memory_order_release);
}

UniqueSpinLock::UniqueSpinLock( SpinLock& lock )
    : lock_(lock), locked_(false) 
{
    lock_.Lock();
    locked_ = true;
}

UniqueSpinLock::~UniqueSpinLock()
{
    if (locked_) 
    {
        lock_.Unlock();
    }
}

void UniqueSpinLock::Lock()
{
    if (!locked_) 
    {
        lock_.Lock();
        locked_ = true;
    }
}

void UniqueSpinLock::Unlock()
{
    if (locked_) 
    {
        lock_.Unlock();
        locked_ = false;
    }
}

UniqueSpinLock::UniqueSpinLock( UniqueSpinLock&& other ) noexcept
    : lock_(other.lock_), locked_(other.locked_) 
{
    other.locked_ = false;
}
