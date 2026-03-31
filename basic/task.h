#pragma once

#include <functional>
#include <future>
#include <memory>
#include <thread>

using Task = std::function<void()>;
using CommonFut = std::future<void>;  
using ThreadPtr = std::shared_ptr<std::thread>;
using ThreadId = std::thread::id;
using TaskPkg = std::packaged_task<void()>;
using Promise = std::promise<void>;
