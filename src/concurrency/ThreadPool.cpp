#include "concurrency/ThreadPool.hpp"

namespace concurrency
{
    ThreadPool::ThreadPool(std::size_t threadCount)
    {
        if (threadCount == 0)
        {
            throw std::invalid_argument(
                "Thread count must be greater than zero");
        }

        workers.reserve(threadCount);

        try
        {
            for (std::size_t i = 0; i < threadCount; ++i)
            {
                workers.emplace_back([this]()
                                     { workerLoop(); });
            }
        }
        catch (...)
        {
            shutdown();
            throw;
        }
    }

    void ThreadPool::workerLoop()
    {
        while (true)
        {
            std::function<void()> task;

            {
                std::unique_lock<std::mutex> lock(mutex);

                condition.wait(lock, [this]()
                               { return stopping || !tasks.empty(); });

                if (stopping && tasks.empty())
                {
                    return;
                }

                task = std::move(tasks.front());

                tasks.pop();
            }

            task();
        }
    }

    void ThreadPool::shutdown()
    {
        {
            std::lock_guard<std::mutex> lock(mutex);

            stopping = true;
        }

        condition.notify_all();

        for (auto &worker : workers)
        {
            if (worker.joinable())
            {
                worker.join();
            }
        }
    }

    ThreadPool::~ThreadPool()
    {
        shutdown();
    }
}
