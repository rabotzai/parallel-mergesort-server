#include "concurrency/ThreadPool.hpp"

#include <iostream>
#include <vector>
#include <future>
#include <chrono>
#include <thread>

int main()
{
    concurrency::ThreadPool pool(4);

    std::vector<std::future<int>> results;

    for (int i = 1; i <= 8; ++i)
    {
        results.push_back(pool.submit([i]()
                                      {
            std::this_thread::sleep_for(
                std::chrono::seconds(1)
            );

            return i * i; }));
    }

    for (auto &result : results)
    {
        std::cout << result.get() << '\n';
    }

    return 0;
}
