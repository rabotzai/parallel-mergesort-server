#include "sorting/ParallelMergeSort.hpp"
#include "sorting/MergeSort.hpp"

#include <future>
#include <vector>
#include <cstddef>
#include <stdexcept>

namespace sorting
{
    namespace
    {
        constexpr std::size_t MIN_PARALLEL_SIZE = 2048;
    }

    std::vector<int> parallelMergeSort(const std::vector<int> &data, std::size_t threadCount)
    {
        if (threadCount == 0)
        {
            throw std::invalid_argument(
                "Thread count must be greater than zero");
        }

        if (threadCount == 1 || data.size() < MIN_PARALLEL_SIZE)
        {
            return mergeSort(data);
        }

        std::size_t mid = data.size() / 2;

        std::vector<int> left(data.begin(), data.begin() + mid);
        std::vector<int> right(data.begin() + mid, data.end());

        std::size_t leftThreads = threadCount / 2;
        std::size_t rightThreads = threadCount - leftThreads;

        auto leftFuture = std::async(
            std::launch::async,
            [&left, leftThreads]()
            {
                return parallelMergeSort(left, leftThreads);
            });

        right = parallelMergeSort(right, rightThreads);
        left = leftFuture.get();

        return merge(left, right);
    }
}
