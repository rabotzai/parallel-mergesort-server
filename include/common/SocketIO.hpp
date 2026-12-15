#pragma once

#include <sys/socket.h>

#include <string>
#include <string_view>
#include <cerrno>
#include <cstddef>

namespace network
{
    inline bool sendAll(
        int socket,
        std::string_view message)
    {
        while (!message.empty())
        {
            auto sent = send(
                socket,
                message.data(),
                message.size(),
                MSG_NOSIGNAL);

            if (sent < 0 && errno == EINTR)
                continue;

            if (sent <= 0)
                return false;

            message.remove_prefix(
                static_cast<std::size_t>(sent));
        }

        return true;
    }

    inline bool readLine(
        int socket,
        std::string &message,
        std::size_t maxLength = 128)
    {
        message.clear();

        char buffer[4096];

        while (true)
        {
            auto received = recv(
                socket,
                buffer,
                sizeof(buffer),
                0);

            if (received < 0 && errno == EINTR)
                continue;

            if (received <= 0)
                return false;

            std::string_view chunk(
                buffer,
                static_cast<std::size_t>(received));

            auto position = chunk.find('\n');

            if (position != std::string_view::npos)
                chunk = chunk.substr(0, position);

            if (chunk.size() > maxLength - message.size())
                return false;

            message.append(chunk);

            if (position != std::string_view::npos)
                return true;
        }
    }
}
