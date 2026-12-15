#pragma once

#include <string>
#include <sstream>
#include <cstddef>

namespace protocol
{
    constexpr std::size_t MAX_ARRAY_SIZE = 1000000;
    constexpr std::size_t MAX_THREADS = 8;

    constexpr std::size_t MAX_RESPONSE_SIZE =
        MAX_ARRAY_SIZE * 12 + 128;

    struct SortRequest
    {
        std::size_t size;
        std::size_t threads;
    };

    inline bool parseRequest(
        const std::string &message,
        SortRequest &request)
    {
        std::istringstream stream(message);

        std::string command;
        std::string extra;

        long long size;
        long long threads;

        if (!(stream >> command >> size >> threads))
            return false;

        if (command != "SORT")
            return false;

        if (stream >> extra)
            return false;

        if (size <= 0 ||
            size > static_cast<long long>(MAX_ARRAY_SIZE))
            return false;

        if (threads <= 0 ||
            threads > static_cast<long long>(MAX_THREADS))
            return false;

        request.size = static_cast<std::size_t>(size);
        request.threads = static_cast<std::size_t>(threads);

        return true;
    }
}
