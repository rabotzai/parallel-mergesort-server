#include "sorting/MergeSort.hpp"

#include <algorithm>
#include "TestCheck.hpp"
#include <iostream>
#include <random>
#include <vector>

void testBasicSort()
{
    const std::vector<int> input = {8, 3, 7, 1, 6, 2};
    const std::vector<int> expected = {1, 2, 3, 6, 7, 8};

    CHECK(sorting::mergeSort(input) == expected);
}

void testEmptyVector()
{
    CHECK(sorting::mergeSort({}).empty());
}

void testSingleElement()
{
    const std::vector<int> input = {42};

    CHECK(sorting::mergeSort(input) == input);
}

void testDuplicates()
{
    const std::vector<int> input = {5, 1, 5, 1};
    const std::vector<int> expected = {1, 1, 5, 5};

    CHECK(sorting::mergeSort(input) == expected);
}

void testNegativeNumbers()
{
    const std::vector<int> input = {-3, 5, -1, 0};
    const std::vector<int> expected = {-3, -1, 0, 5};

    CHECK(sorting::mergeSort(input) == expected);
}

void testAlreadySorted()
{
    const std::vector<int> input = {1, 2, 3, 4, 5};

    CHECK(sorting::mergeSort(input) == input);
}

void testReverseSorted()
{
    const std::vector<int> input = {5, 4, 3, 2, 1};
    const std::vector<int> expected = {1, 2, 3, 4, 5};

    CHECK(sorting::mergeSort(input) == expected);
}

void testInputUnchanged()
{
    std::vector<int> input = {5, 3, 1, 2};
    const auto original = input;

    sorting::mergeSort(input);

    CHECK(input == original);
}

void testLargeRandomVector()
{
    std::mt19937 generator(42);
    std::uniform_int_distribution<int> distribution(-10000, 10000);

    std::vector<int> input(100000);

    for (auto &number : input)
        number = distribution(generator);

    auto expected = input;
    std::sort(expected.begin(), expected.end());

    CHECK(sorting::mergeSort(input) == expected);
}

int main()
{
    testBasicSort();
    testEmptyVector();
    testSingleElement();
    testDuplicates();
    testNegativeNumbers();
    testAlreadySorted();
    testReverseSorted();
    testInputUnchanged();
    testLargeRandomVector();

    std::cout << "All 9 tests passed!\n";

    return 0;
}
