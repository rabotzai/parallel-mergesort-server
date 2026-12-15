#pragma once

#include <vector>
#include <cstddef>

namespace sorting
{
    std::vector<int> parallelMergeSort(const std::vector<int> &data, std::size_t threadCount = 2);
}