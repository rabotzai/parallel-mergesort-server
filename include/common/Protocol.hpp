#pragma once

#include <charconv>
#include <cstddef>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>

namespace protocol
{
    constexpr std::size_t MAX_ARRAY_SIZE = 1000000;
    constexpr std::size_t MAX_THREADS = 8;
    constexpr std::size_t MAX_RESPONSE_SIZE = MAX_ARRAY_SIZE * 12 + 128;

    struct SortRequest
    {
        std::size_t size;
        std::size_t threads;
    };

    inline bool parsePositiveInteger(std::string_view token,
                                     std::size_t maximum,
                                     std::size_t &value)
    {
        if (token.empty())
            return false;

        std::size_t parsed = 0;
        const auto end = token.data() + token.size();
        const auto result = std::from_chars(token.data(), end, parsed);

        if (result.ec != std::errc{} || result.ptr != end ||
            parsed == 0 || parsed > maximum)
            return false;

        value = parsed;
        return true;
    }

    inline bool parseRequest(const std::string &message,
                             SortRequest &request)
    {
        std::istringstream stream(message);
        std::string command, sizeToken, threadsToken, extra;

        if (!(stream >> command >> sizeToken >> threadsToken) ||
            command != "SORT" || (stream >> extra))
            return false;

        SortRequest parsed{};
        if (!parsePositiveInteger(sizeToken, MAX_ARRAY_SIZE, parsed.size) ||
            !parsePositiveInteger(threadsToken, MAX_THREADS, parsed.threads))
            return false;

        request = parsed;
        return true;
    }
}
