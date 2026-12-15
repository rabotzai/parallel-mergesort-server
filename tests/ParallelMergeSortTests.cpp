#include "sorting/ParallelMergeSort.hpp"

#include <algorithm>
#include "TestCheck.hpp"
#include <future>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

using sorting::parallelMergeSort;

void testEdgeCases()
{
    CHECK(parallelMergeSort({}, 4).empty());

    CHECK(parallelMergeSort({42}, 4) ==
           std::vector<int>{42});

    CHECK((parallelMergeSort({3, 1, 2}, 4) ==
            std::vector<int>{1, 2, 3}));
}

void testDifferentThreadCounts()
{
    std::mt19937 generator(42);
    std::uniform_int_distribution<int> distribution(
        -100000, 100000
    );

    std::vector<int> input(100000);

    for (auto& number : input)
        number = distribution(generator);

    const auto original = input;

    auto expected = input;
    std::sort(expected.begin(), expected.end());

    for (std::size_t threads : {1, 2, 3, 4, 5, 8})
    {
        auto result = parallelMergeSort(input, threads);

        CHECK(result == expected);
        CHECK(input == original);

        std::cout << "Threads: " << threads
                  << " - OK\n";
    }
}

void testInvalidThreadCount()
{
    bool exceptionCaught = false;

    try
    {
        parallelMergeSort({3, 2, 1}, 0);
    }
    catch (const std::invalid_argument&)
    {
        exceptionCaught = true;
    }

    CHECK(exceptionCaught);
}

void testConcurrentCalls()
{
    const std::vector<int> inputA(10000, 5);

    std::vector<int> inputB(10000);

    std::mt19937 generator(42);

    for (auto& number : inputB)
        number = static_cast<int>(generator() % 10000);

    auto expectedB = inputB;
    std::sort(expectedB.begin(), expectedB.end());

    auto futureA = std::async(
        std::launch::async,
        [&inputA]()
        {
            return parallelMergeSort(inputA, 4);
        }
    );

    auto futureB = std::async(
        std::launch::async,
        [&inputB]()
        {
            return parallelMergeSort(inputB, 4);
        }
    );

    auto resultA = futureA.get();
    auto resultB = futureB.get();

    CHECK(resultA == inputA);
    CHECK(resultB == expectedB);
}

int main()
{
    testEdgeCases();
    testDifferentThreadCounts();
    testInvalidThreadCount();
    testConcurrentCalls();

    std::cout << "All parallel tests passed!\n";

    return 0;
}
