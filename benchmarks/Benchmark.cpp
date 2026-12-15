#include "sorting/ParallelMergeSort.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <stdexcept>
#include <thread>
#include <vector>

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr std::array<std::size_t, 3> SIZES{10000, 100000, 1000000};
    constexpr std::array<std::size_t, 4> THREADS{1, 2, 4, 8};
    constexpr std::size_t RUNS = 5;

    std::vector<int> generateData(std::size_t size)
    {
        std::mt19937 generator(42);
        std::uniform_int_distribution<int> distribution(-100000, 100000);
        std::vector<int> data(size);
        for (auto& value : data)
            value = distribution(generator);
        return data;
    }

    double measure(const std::vector<int>& data,
                   const std::vector<int>& expected,
                   std::size_t threads)
    {
        const auto start = Clock::now();
        const auto result = sorting::parallelMergeSort(data, threads);
        const auto end = Clock::now();

        // Verification is deliberately outside the timed interval.
        if (result != expected)
            throw std::runtime_error("Incorrect sorting result");

        return std::chrono::duration<double, std::milli>(end - start).count();
    }

    double average(const std::vector<double>& values)
    {
        return std::accumulate(values.begin(), values.end(), 0.0)
               / static_cast<double>(values.size());
    }
}

int main()
{
    try
    {
        std::cerr << "Hardware concurrency hint: "
                  << std::thread::hardware_concurrency() << '\n';
        std::cout << "size,threads,runs,avg_ms,min_ms,max_ms,speedup,efficiency_pct\n";
        std::cout << std::fixed << std::setprecision(6);

        for (const auto size : SIZES)
        {
            const auto data = generateData(size);
            auto expected = data;
            std::sort(expected.begin(), expected.end());

            std::array<std::vector<double>, THREADS.size()> samples;

            // One untimed warm-up per configuration.
            for (const auto threads : THREADS)
                (void)measure(data, expected, threads);

            // Rotate the starting configuration to reduce order bias.
            for (std::size_t run = 0; run < RUNS; ++run)
            {
                for (std::size_t step = 0; step < THREADS.size(); ++step)
                {
                    const auto i = (run + step) % THREADS.size();
                    samples[i].push_back(measure(data, expected, THREADS[i]));
                }
            }

            const double baseline = average(samples[0]);

            for (std::size_t i = 0; i < THREADS.size(); ++i)
            {
                const double mean = average(samples[i]);
                const double speedup = baseline / mean;
                const double efficiency = 100.0 * speedup / THREADS[i];
                const auto bounds = std::minmax_element(samples[i].begin(), samples[i].end());

                std::cout << size << ',' << THREADS[i] << ',' << RUNS << ','
                          << mean << ',' << *bounds.first << ',' << *bounds.second << ','
                          << speedup << ',' << efficiency << '\n';
            }
        }
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Benchmark failed: " << error.what() << '\n';
        return 1;
    }
}
