#include <iostream>
#include <iomanip>
#include <vector>
#include <atomic>
#include <chrono>
#include <thread>
#include <mutex>
#include <cassert>

#include "timer/hd_timer.h"

using Clock = std::chrono::steady_clock;
using Ms    = std::chrono::milliseconds;
using Us    = std::chrono::microseconds;

// ─── 辅助：打印带颜色的标题 ──────────────────────────────────────────────────
static void PrintSection(const char* title)
{
    std::cout << "\n\033[1;34m══════ " << title << " ══════\033[0m\n";
}

// ─── 精度记录 ──────────────────────────────────────────────────────────────────
struct HitRecord
{
    long long expectedMs;  // 期望触发时刻（相对测试开始）
    long long actualMs;    // 实际触发时刻（相对测试开始）
};

static std::mutex            g_recordMu;
static std::vector<HitRecord> g_records;

static void RecordHit(long long expectedMs, Clock::time_point origin)
{
    long long actualMs = std::chrono::duration_cast<Ms>(Clock::now() - origin).count();
    std::lock_guard<std::mutex> lk(g_recordMu);
    g_records.push_back({expectedMs, actualMs});
}

static void PrintAccuracy(const std::string& label)
{
    std::lock_guard<std::mutex> lk(g_recordMu);
    if (g_records.empty())
    {
        std::cout << "[" << label << "] no records\n";
        return;
    }

    long long maxErr = 0, sumErr = 0;
    std::cout << std::left
              << std::setw(6)  << "  #"
              << std::setw(14) << "expected(ms)"
              << std::setw(14) << "actual(ms)"
              << "error(ms)\n";

    for (size_t i = 0; i < g_records.size(); ++i)
    {
        long long err = std::abs(g_records[i].actualMs - g_records[i].expectedMs);
        sumErr += err;
        maxErr  = std::max(maxErr, err);
        std::cout << "  " << std::setw(4)  << (i + 1)
                          << std::setw(14) << g_records[i].expectedMs
                          << std::setw(14) << g_records[i].actualMs
                          << err << "\n";
    }
    long long avgErr = sumErr / static_cast<long long>(g_records.size());
    std::cout << "  \033[1;32m[" << label << "] hits=" << g_records.size()
              << "  avg_err=" << avgErr << "ms  max_err=" << maxErr << "ms\033[0m\n";
    g_records.clear();
}

// ─────────────────────────────────────────────────────────────────────────────
// 测试 1：基础单次任务准确性
// ─────────────────────────────────────────────────────────────────────────────
static void Test_OneShot_Accuracy()
{
    PrintSection("Test 1 : OneShot Accuracy");

    HDHeapTimer timer;
    auto origin = Clock::now();

    // 分别延迟 50/100/200/500 ms 触发一次
    const int delays[] = {50, 100, 200, 500};
    std::atomic<int> done{0};
    const int total = sizeof(delays) / sizeof(delays[0]);

    for (int d : delays)
    {
        timer.AddTask([d, origin, &done]() {
            RecordHit(d, origin);
            ++done;
        }, /*intervalMs=*/0, /*times=*/1, /*delayMs=*/d);
    }

    // 等待全部触发（最多 2s）
    auto deadline = origin + Ms(2000);
    while (done.load() < total && Clock::now() < deadline)
    {
        std::this_thread::sleep_for(Ms(10));
    }
    assert(done.load() == total && "OneShot: not all tasks fired");

    PrintAccuracy("OneShot");
}

// ─────────────────────────────────────────────────────────────────────────────
// 测试 2：周期任务准确性（5次 × 100ms）
// ─────────────────────────────────────────────────────────────────────────────
static void Test_Periodic_Accuracy()
{
    PrintSection("Test 2 : Periodic Accuracy (5x100ms)");

    HDHeapTimer timer;
    auto origin = Clock::now();
    std::atomic<int> count{0};
    const int N = 5;

    timer.AddTask([&count, origin]() {
        int idx = ++count;                         // 1-based
        RecordHit((idx - 1) * 100LL, origin);     // fires at 0,100,200,300,400ms
    }, /*intervalMs=*/100, /*times=*/N, /*delayMs=*/0);

    auto deadline = origin + Ms(N * 100 + 500);
    while (count.load() < N && Clock::now() < deadline)
    {
        std::this_thread::sleep_for(Ms(10));
    }
    assert(count.load() == N && "Periodic: not all ticks fired");

    PrintAccuracy("Periodic");
}

// ─────────────────────────────────────────────────────────────────────────────
// 测试 3：Stop → ClearTasks → Restart 循环（3轮）
// ─────────────────────────────────────────────────────────────────────────────
static void Test_StopClearRestart_Cycle()
{
    PrintSection("Test 3 : Stop / ClearTasks / Restart  (3 cycles)");

    HDHeapTimer timer;

    for (int cycle = 1; cycle <= 3; ++cycle)
    {
        std::cout << "  -- cycle " << cycle << " --\n";

        auto origin = Clock::now();
        std::atomic<int> count{0};
        const int N = 3;

        timer.AddTask([&count, origin]() {
            int idx = ++count;
            RecordHit((idx - 1) * 80LL, origin);  // fires at 0,80,160ms
        }, 80, N, 0);

        // 等所有任务触发
        auto deadline = origin + Ms(N * 80 + 300);
        while (count.load() < N && Clock::now() < deadline)
        {
            std::this_thread::sleep_for(Ms(10));
        }
        assert(count.load() == N && "Cycle: not all ticks fired");
        PrintAccuracy("cycle-" + std::to_string(cycle));

        // Stop + ClearTasks（验证阻塞语义：Clear 必须在 Stop 后调用，
        // 否则 worker 线程持有 mutex 时 ClearTasks 内的 cv_.wait 可能死锁）
        timer.Stop();
        timer.ClearTasks();

        // 在 Stop 状态加入一个"不应被执行"的任务，然后 Clear 掉
        std::atomic<bool> ghost{false};
        timer.AddTask([&ghost]() { ghost = true; }, 50, 1, 0);
        timer.ClearTasks(); // 立即清空，ghost 不应触发

        timer.Restart();

        std::this_thread::sleep_for(Ms(150)); // 多等 150ms 确认 ghost 没执行
        assert(!ghost.load() && "ClearTasks: ghost task should NOT have fired");
        std::cout << "  ghost task correctly suppressed\n";
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// 测试 4：大批量任务 + Stop + Restart 后任务为空验证
// ─────────────────────────────────────────────────────────────────────────────
static void Test_BulkThenRestart()
{
    PrintSection("Test 4 : Bulk insert → Stop → Clear → Restart → verify empty");

    HDHeapTimer timer;
    const int BULK = 50;
    std::atomic<int> fired{0};

    // 延迟 5000ms 的任务，确保 Stop 前不会触发
    for (int i = 0; i < BULK; ++i)
    {
        timer.AddTask([&fired]() { ++fired; }, 0, 1, 5000);
    }

    std::this_thread::sleep_for(Ms(50)); // 确保任务已入队
    timer.Stop();
    timer.ClearTasks();
    timer.Restart();

    // 再等 200ms，任何一个 ghost 触发都算失败
    std::this_thread::sleep_for(Ms(200));
    assert(fired.load() == 0 && "BulkRestart: ghost tasks fired after Clear");
    std::cout << "  bulk ghost suppression OK  (fired=" << fired.load() << ")\n";

    // 重启后新任务正常跑
    auto origin = Clock::now();
    std::atomic<int> newCount{0};
    timer.AddTask([&newCount, origin]() {
        int idx = ++newCount;
        RecordHit((idx - 1) * 60LL, origin);  // fires at 0,60,120ms
    }, 60, 3, 0);

    auto deadline = origin + Ms(3 * 60 + 300);
    while (newCount.load() < 3 && Clock::now() < deadline)
    {
        std::this_thread::sleep_for(Ms(10));
    }
    assert(newCount.load() == 3 && "BulkRestart: new tasks after restart failed");
    PrintAccuracy("post-restart");
}

// ─────────────────────────────────────────────────────────────────────────────
int main()
{
    std::cout << "\033[1;33m========== HDTimer Test Suite ==========\033[0m\n";

    Test_OneShot_Accuracy();
    Test_Periodic_Accuracy();
    Test_StopClearRestart_Cycle();
    Test_BulkThenRestart();

    std::cout << "\n\033[1;32m========== All tests PASSED ==========\033[0m\n";
    return 0;
}
