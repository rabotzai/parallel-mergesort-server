#include "concurrency/ThreadPool.hpp"
#include "TestCheck.hpp"

#include <atomic>
#include <chrono>
#include <future>
#include <iostream>
#include <stdexcept>
#include <vector>

using concurrency::ThreadPool;
using namespace std::chrono_literals;

void testInvalidThreadCount()
{
    bool caught = false;
    try { ThreadPool pool(0); }
    catch (const std::invalid_argument&) { caught = true; }
    CHECK(caught);
}

void testResultsAndExceptions()
{
    ThreadPool pool(2);
    auto result = pool.submit([] { return 42; });
    CHECK(result.get() == 42);

    auto failure = pool.submit([]() -> int { throw std::logic_error("test"); });
    bool caught = false;
    try { failure.get(); }
    catch (const std::logic_error&) { caught = true; }
    CHECK(caught);
    CHECK(pool.submit([] { return 7; }).get() == 7);

    std::atomic<int> count{0};
    pool.submit([&] { ++count; }).get();
    CHECK(count == 1);
}

void testConcurrentWorkers()
{
    ThreadPool pool(2);
    // Declared after pool: on failure, destruction releases waiting workers.
    std::promise<void> release;
    const auto gate = release.get_future().share();
    std::promise<void> startedA, startedB;
    auto readyA = startedA.get_future();
    auto readyB = startedB.get_future();
    auto a = pool.submit([gate, started = std::move(startedA)]() mutable {
        started.set_value(); gate.wait();
    });
    auto b = pool.submit([gate, started = std::move(startedB)]() mutable {
        started.set_value(); gate.wait();
    });
    const bool simultaneous = readyA.wait_for(2s) == std::future_status::ready &&
                              readyB.wait_for(2s) == std::future_status::ready;
    release.set_value();
    a.get(); b.get();
    CHECK(simultaneous);
}

void testBoundedQueue()
{
    ThreadPool pool(1);
    std::promise<void> release, started;
    auto gate = release.get_future().share();
    auto ready = started.get_future();
    auto blocker = pool.submit([gate, signal = std::move(started)]() mutable {
        signal.set_value(); gate.wait();
    });
    CHECK(ready.wait_for(2s) == std::future_status::ready);

    std::vector<std::future<int>> pending;
    for (int i = 0; i < 16; ++i)
        pending.push_back(pool.submit([i] { return i; }));

    bool rejected = false;
    try { pool.submit([] {}); }
    catch (const std::runtime_error&) { rejected = true; }

    release.set_value();
    blocker.get();
    CHECK(rejected);
    for (int i = 0; i < 16; ++i)
        CHECK(pending[static_cast<std::size_t>(i)].get() == i);
    CHECK(pool.submit([] { return 99; }).get() == 99);
}

void testGracefulShutdown()
{
    std::vector<std::future<int>> results;
    {
        ThreadPool pool(2);
        for (int i = 0; i < 10; ++i)
            results.push_back(pool.submit([i] { return i * i; }));
    }
    for (int i = 0; i < 10; ++i)
    {
        auto& result = results[static_cast<std::size_t>(i)];
        CHECK(result.wait_for(0s) == std::future_status::ready);
        CHECK(result.get() == i * i);
    }
}

int main()
{
    testInvalidThreadCount();
    testResultsAndExceptions();
    testConcurrentWorkers();
    testBoundedQueue();
    testGracefulShutdown();
    std::cout << "All thread pool tests passed!\n";
}
