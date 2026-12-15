#include "sorting/MergeSort.hpp"

#include <vector>
#include <cstddef>

namespace sorting
{
    std::vector<int> merge(const std::vector<int> &left, const std::vector<int> &right)
    {
        std::vector<int> result;
        result.reserve(left.size() + right.size());
        std::size_t i = 0, j = 0;

        while (i < left.size() && j < right.size())
        {

            if (left.at(i) <= right.at(j))
            {
                result.push_back(left.at(i));
                i++;
            }
            else
            {
                result.push_back(right.at(j));
                j++;
            }
        }

        for (; i < left.size(); i++)
        {
            result.push_back(left.at(i));
        }
        for (; j < right.size(); j++)
        {
            result.push_back(right.at(j));
        }

        return result;
    }
    std::vector<int> mergeSort(const std::vector<int> &data)
    {
        if (data.empty())
            return {};

        if (data.size() == 1)
            return {data.front()};

        std::size_t mid = data.size() / 2;
        std::vector<int> left(data.begin(), data.begin() + mid);
        std::vector<int> right(data.begin() + mid, data.end());

        left = mergeSort(left);
        right = mergeSort(right);

        return merge(left, right);
    }
}