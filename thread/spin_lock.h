#pragma once

#include <atomic>

class SpinLock {
public:
    SpinLock() = default;

    void Lock();

    bool TryLock();

    void Unlock();

private:
    std::atomic_flag flag = ATOMIC_FLAG_INIT;
};

class UniqueSpinLock {
public:
    explicit UniqueSpinLock(SpinLock& lock);

    ~UniqueSpinLock();

    void Lock();

    void Unlock();

    // ½ûÖ¹¿½±´
    UniqueSpinLock(const UniqueSpinLock&) = delete;
    UniqueSpinLock& operator=(const UniqueSpinLock&) = delete;

    // Ö§³ÖÒÆ¶¯
    UniqueSpinLock(UniqueSpinLock&& other) noexcept;
        

private:
    SpinLock& lock_;
    bool locked_;
};
