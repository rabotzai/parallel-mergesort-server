#pragma once

#include <stdexcept>
#include <string>

// Unlike assert(), CHECK evaluates its expression in Release builds too.
inline void check(bool result, const char* expression,
                  const char* file, int line)
{
    if (!result)
        throw std::runtime_error(std::string(file) + ':' +
                                 std::to_string(line) +
                                 ": CHECK failed: " + expression);
}

#define CHECK(...) check(static_cast<bool>((__VA_ARGS__)), #__VA_ARGS__, __FILE__, __LINE__)
