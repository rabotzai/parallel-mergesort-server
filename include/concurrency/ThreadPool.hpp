#pragma once

#include <vector>
#include <thread>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <utility>
#include <type_traits>
#include <stdexcept>
#include <cstddef>

namespace concurrency
{
    class ThreadPool
    {
    public:
        explicit ThreadPool(std::size_t threadCount);

        ~ThreadPool();

        ThreadPool(const ThreadPool &) = delete;
        ThreadPool &operator=(const ThreadPool &) = delete;

        template <typename F>
        auto submit(F &&function)
            -> std::future<std::invoke_result_t<F>>;

    private:
        static constexpr std::size_t MAX_PENDING_TASKS = 16;
        std::vector<std::thread> workers;

        std::queue<std::function<void()>> tasks;

        std::mutex mutex;

        std::condition_variable condition;

        bool stopping = false;

        void workerLoop();
        void shutdown();
    };

    template <typename F>
    auto ThreadPool::submit(F &&function)
        -> std::future<std::invoke_result_t<F>>
    {
        using Result = std::invoke_result_t<F>;

        auto task =
            std::make_shared<std::packaged_task<Result()>>(
                std::forward<F>(function));

        auto future = task->get_future();

        {
            std::lock_guard<std::mutex> lock(mutex);

            if (stopping)
            {
                throw std::runtime_error(
                    "ThreadPool is stopping");
            }

            if (tasks.size() >= MAX_PENDING_TASKS)
            {
                throw std::runtime_error(
                    "ThreadPool queue is full");
            }

            tasks.emplace([task]()
                          { (*task)(); });
        }

        condition.notify_one();

        return future;
    }

}
