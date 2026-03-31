#include "InfiApplication.h"
#include <system_error>
#include <cstring>
#include <stdexcept>
#include <vector>
#include <cstdio>
#include <thread>
#include <chrono>


// 初始化静态成员
InfiApplication* InfiApplication::instance_ = nullptr;
const char* InfiApplication::signalReason_ = "Unknown signal";

InfiApplication& InfiApplication::Instance()
{
    static InfiApplication instance;
    return instance;
}

// 安全输出实现（平台相关）
void InfiApplication::SafeWriteStderr(const char* msg, size_t len)
{
#ifdef _WIN32
    DWORD written;
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), msg, static_cast<DWORD>(len), &written, NULL);
#else
    write(STDERR_FILENO, msg, len);
    fsync(STDERR_FILENO);
#endif
}

void InfiApplication::SafeWriteStdout(const char* msg, size_t len)
{
#ifdef _WIN32
    DWORD written;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), msg, static_cast<DWORD>(len), &written, NULL);
#else
    write(STDOUT_FILENO, msg, len);
    fsync(STDOUT_FILENO);
#endif
}

bool InfiApplication::ShouldExit() const
{
    return exitRequested_.load(std::memory_order_acquire);
}

InfiApplication::InfiApplication()
    : exitRequested_(false)
    , forcedExitRequested_(false)
    , quitHandler_(nullptr)
    , initialized_(false)
#ifdef _WIN32
    , wakeupEvent_(nullptr)
#else
    , wakeupPipe_{-1, -1}
#endif
{
    // 创建平台特定的唤醒机制
#ifdef _WIN32
    wakeupEvent_ = CreateEvent(NULL, TRUE, FALSE, NULL);
    if(!wakeupEvent_)
    {
        throw system_error(static_cast<int>(GetLastError()), system_category(), "CreateEvent failed");
    }
#else
    if(pipe(wakeupPipe_) == -1)
    {
        throw std::system_error(errno, std::system_category(), "pipe creation failed");
    }
    if(fcntl(wakeupPipe_[0], F_SETFL, O_NONBLOCK) == -1)
    {
        int saved_errno = errno;
        close(wakeupPipe_[0]);
        close(wakeupPipe_[1]);
        throw std::system_error(saved_errno, std::system_category(), "fcntl failed");
    }
#endif
    instance_ = this;
}

InfiApplication::~InfiApplication()
{
    PlatformTeardown();

#ifdef _WIN32
    if(wakeupEvent_)
    {
        CloseHandle(wakeupEvent_);
        wakeupEvent_ = nullptr;
    }
#else
    if(wakeupPipe_[0] != -1)
    {
        close(wakeupPipe_[0]);
        wakeupPipe_[0] = -1;
    }
    if(wakeupPipe_[1] != -1)
    {
        close(wakeupPipe_[1]);
        wakeupPipe_[1] = -1;
    }
#endif

    instance_ = nullptr;
}

void InfiApplication::Initialize()
{
    if(initialized_) return;

    PlatformSetup();
    initialized_ = true;

    SafeWriteStdout("InfiApplication initialized\n", 28);
}

void InfiApplication::PlatformSetup()
{
#ifdef _WIN32
    if(!SetConsoleCtrlHandler(HandleWindowsSignal, TRUE))
    {
        throw system_error(static_cast<int>(GetLastError()), system_category(),
            "SetConsoleCtrlHandler failed");
    }
#else
    struct sigaction sa;
    sa.sa_handler = HandleSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART; // 自动重启被信号中断的系统调用

    const std::vector<int> signals = {SIGINT, SIGTERM, SIGQUIT, SIGHUP};
    for(int sig : signals)
    {
        if(sigaction(sig, &sa, NULL) == -1)
        {
            // 信号安全的错误处理
            const char msg[] = "sigaction failed for signal\n";
            SafeWriteStderr(msg, sizeof(msg) - 1);
        }
    }
    signal(SIGPIPE, SIG_IGN); // 忽略管道破裂信号
#endif
}

void InfiApplication::PlatformTeardown()
{
#ifdef _WIN32
    SetConsoleCtrlHandler(NULL, FALSE);
#else
    const std::vector<int> signals = {SIGINT, SIGTERM, SIGQUIT, SIGHUP};
    for(int sig : signals)
    {
        signal(sig, SIG_DFL);
    }
#endif
}

void InfiApplication::SignalMainThread()
{
#ifdef _WIN32
    if(wakeupEvent_)
    {
        SetEvent(wakeupEvent_);
    }
#else
    if(wakeupPipe_[1] == -1) return;

    char dummy = '!';
    // 非阻塞写入（性能优化）
    while(write(wakeupPipe_[1], &dummy, 1) == -1)
    {
        if(errno == EAGAIN || errno == EWOULDBLOCK)
        {
            // 管道已满，但已经有一个唤醒事件，忽略
            return;
        }
        if(errno == EINTR) continue; // 信号中断，重试

        // 信号安全的错误处理
        const char msg[] = "Write to wakeup pipe failed\n";
        SafeWriteStderr(msg, sizeof(msg) - 1);
        return;
    }
#endif
}

void InfiApplication::ClearWakeupPipe()
{
#ifndef _WIN32
    if(wakeupPipe_[0] == -1) return;

    char buffer[256];
    while(true)
    {
        ssize_t count = read(wakeupPipe_[0], buffer, sizeof(buffer));
        if(count < 0)
        {
            if(errno == EINTR) continue;  // 被信号中断，重试
            if(errno == EAGAIN || errno == EWOULDBLOCK) break; // 无数据
            break; // 其他错误
        }
        if(count == 0) break; // 管道关闭
        // 如果读取的字节数小于缓冲区大小，说明已经读完
        if(static_cast<size_t>(count) < sizeof(buffer))
            break;
    }
#endif
}

void InfiApplication::Exec()
{
    if(!initialized_)
    {
        throw std::runtime_error("Must call Initialize() before Exec()");
    }

    SafeWriteStdout("Main thread entering event loop\n", 31);

    // 主线程阻塞等待退出信号
    while(!exitRequested_.load(std::memory_order_acquire))
    {
#ifdef _WIN32
        DWORD result = WaitForSingleObject(wakeupEvent_, INFINITE);
        if(result == WAIT_FAILED)
        {
            DWORD error = GetLastError();
            char msg[256];
            snprintf(msg, sizeof(msg), "WaitForSingleObject failed: %lu\n", error);
            SafeWriteStderr(msg, strlen(msg));
            break;
        }
        ResetEvent(wakeupEvent_);
#else
        struct pollfd pfd = {wakeupPipe_[0], POLLIN, 0};
        int ready = poll(&pfd, 1, -1);
        if(ready == -1)
        {
            if(errno == EINTR) continue;

            char msg[256];
            snprintf(msg, sizeof(msg), "poll failed: %s\n", strerror(errno));
            SafeWriteStderr(msg, strlen(msg));
            break;
        }
        ClearWakeupPipe();
#endif

        // 处理强制退出信号
        if(forcedExitRequested_.exchange(false, std::memory_order_acq_rel))
        {
            if(forcedExitHandler_)
            {
                forcedExitHandler_(signalReason_);
            }
            exitRequested_.store(true, std::memory_order_release);
        }
    }

    // 执行退出处理
    if(quitHandler_)
    {
        try
        {
            quitHandler_();
        }
        catch(const std::exception& e)
        {
            std::string msg = "Error in quit handler: " + std::string(e.what()) + "\n";
            SafeWriteStderr(msg.c_str(), msg.size());
        }
    }

    SafeWriteStdout("Main thread exiting normally\n", 30);
}

void InfiApplication::Quit()
{
    if(!exitRequested_.exchange(true, std::memory_order_acq_rel))
    {
        SignalMainThread();
    }
}

#ifdef _WIN32
BOOL WINAPI InfiApplication::HandleWindowsSignal(DWORD signal)
{
    if(!instance_) return FALSE;

    // 信号处理使用原子操作，确保线程安全
    switch(signal)
    {
    case CTRL_C_EVENT:
        signalReason_ = "CTRL_C_EVENT";
        break;
    case CTRL_BREAK_EVENT:
        signalReason_ = "CTRL_BREAK_EVENT";
        break;
    case CTRL_CLOSE_EVENT:
        signalReason_ = "CTRL_CLOSE_EVENT";
        break;
    case CTRL_LOGOFF_EVENT:
        signalReason_ = "CTRL_LOGOFF_EVENT";
        break;
    case CTRL_SHUTDOWN_EVENT:
        signalReason_ = "CTRL_SHUTDOWN_EVENT";
        break;
    default:
        return FALSE;
    }

    instance_->forcedExitRequested_.store(true, memory_order_release);
    instance_->SignalMainThread();
    return TRUE;
}
#else
void InfiApplication::HandleSignal(int signal)
{
    if(!instance_) return;

    // 信号处理使用原子操作，确保线程安全
    switch(signal)
    {
    case SIGINT:  signalReason_ = "SIGINT (Ctrl+C)"; break;
    case SIGTERM: signalReason_ = "SIGTERM"; break;
    case SIGQUIT: signalReason_ = "SIGQUIT (Ctrl+\\)"; break;
    case SIGHUP:  signalReason_ = "SIGHUP"; break;
    default:      signalReason_ = "Unknown signal"; break;
    }

    instance_->forcedExitRequested_.store(true, std::memory_order_release);
    instance_->SignalMainThread();
}
#endif