#pragma once

#include <atomic>
#include <functional>
#include <string>

#ifdef _WIN32
#include <Windows.h>
#else
#include <unistd.h>
#include <fcntl.h>
#include <sys/poll.h>
#include <csignal>
#endif

class InfiApplication
{
public:
    static InfiApplication& Instance();

    InfiApplication(const InfiApplication&) = delete;
    InfiApplication& operator=(const InfiApplication&) = delete;

    // 初始化应用（主线程）
    void Initialize();

    // 主事件循环（阻塞直到退出）
    void Exec();

    // 请求退出（线程安全）
    void Quit();

    // 检查是否请求退出（外部线程使用）
    bool ShouldExit() const;

    // 设置退出处理函数（主线程执行）
    void SetQuitHandler(std::function<void()> handler)
    {
        quitHandler_ = std::move(handler);
    }

    // 设置强制退出处理函数（主线程执行）
    void SetForcedExitHandler(std::function<void(const std::string&)> handler)
    {
        forcedExitHandler_ = std::move(handler);
    }

private:
    InfiApplication();
    ~InfiApplication();

    void PlatformSetup();
    void PlatformTeardown();
    void SignalMainThread();
    void ClearWakeupPipe();

    static void SafeWriteStderr(const char* msg, size_t len);
    static void SafeWriteStdout(const char* msg, size_t len);

#ifdef _WIN32
    static BOOL WINAPI HandleWindowsSignal(DWORD signal);
#else
    static void HandleSignal(int signal);
#endif

private:
    // 生命周期状态
    std::atomic<bool>                       exitRequested_;
    std::atomic<bool>                       forcedExitRequested_;
    std::function<void()>                   quitHandler_;
    std::function<void(const std::string&)> forcedExitHandler_;

    // 跨平台唤醒机制
#ifdef _WIN32
    HANDLE                                  wakeupEvent_;
#else
    int                                     wakeupPipe_[2];
#endif

    static InfiApplication*                 instance_;
    static const char*                      signalReason_;

    // 初始化状态
    bool                                    initialized_;
};