#include "common/Protocol.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <poll.h>
#include <cerrno>
#include <chrono>
#include <thread>
#include <string_view>

#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <algorithm>
#include <cstdio>

namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    constexpr int MAX_ATTEMPTS = 3;
    constexpr auto CONNECT_TIMEOUT = 2s;
    constexpr auto RETRY_DELAY = 500ms;
    constexpr auto SEND_TIMEOUT = 5s;
    constexpr auto RESPONSE_TIMEOUT = 80s;

    struct SocketGuard
    {
        int fd;
        ~SocketGuard()
        {
            if (fd >= 0)
                close(fd);
        }
        SocketGuard(const SocketGuard &) = delete;
        SocketGuard &operator=(const SocketGuard &) = delete;
        explicit SocketGuard(int fd) : fd(fd) {}
    };

    bool waitReady(int fd, short events, Clock::time_point deadline)
    {
        while (true)
        {
            auto remaining = deadline - Clock::now();
            if (remaining <= Clock::duration::zero())
                return false;

            auto ms = std::chrono::ceil<std::chrono::milliseconds>(remaining);
            pollfd descriptor{fd, events, 0};
            int ready = poll(&descriptor, 1, static_cast<int>(ms.count()));

            if (ready < 0 && errno == EINTR)
                continue;
            if (ready <= 0 || Clock::now() >= deadline)
                return false;

            return (descriptor.revents & POLLNVAL) == 0 &&
                   (descriptor.revents & (events | POLLERR | POLLHUP)) != 0;
        }
    }

    int connectWithRetry(const sockaddr_in &address)
    {
        for (int attempt = 1; attempt <= MAX_ATTEMPTS; ++attempt)
        {
            SocketGuard socketGuard(socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK, 0));
            int fd = socketGuard.fd;
            if (fd < 0)
            {
                std::perror("socket");
                return -1;
            }

            auto deadline = Clock::now() + CONNECT_TIMEOUT;
            int result = connect(fd, reinterpret_cast<const sockaddr *>(&address),
                                 sizeof(address));
            bool connected = result == 0;

            if (result < 0 && (errno == EINPROGRESS || errno == EINTR))
            {
                if (waitReady(fd, POLLOUT, deadline))
                {
                    int error = 0;
                    socklen_t length = sizeof(error);
                    connected = getsockopt(fd, SOL_SOCKET, SO_ERROR,
                                           &error, &length) == 0 &&
                                error == 0;
                }
            }

            if (connected)
            {
                socketGuard.fd = -1;
                return fd;
            }

            std::cerr << "Connection attempt " << attempt << '/'
                      << MAX_ATTEMPTS << " failed\n";
            if (attempt < MAX_ATTEMPTS)
                std::this_thread::sleep_for(RETRY_DELAY);
        }
        return -1;
    }

    bool sendRequest(int fd, std::string_view message)
    {
        const auto deadline = Clock::now() + SEND_TIMEOUT;
        while (!message.empty())
        {
            if (!waitReady(fd, POLLOUT, deadline))
                return false;

            auto sent = send(fd, message.data(), message.size(), MSG_NOSIGNAL);
            if (sent < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
                continue;
            if (sent <= 0)
                return false;
            message.remove_prefix(static_cast<std::size_t>(sent));
        }
        return true;
    }

    bool receiveResponse(int fd, std::string &response)
    {
        const auto deadline = Clock::now() + RESPONSE_TIMEOUT;
        char buffer[4096];
        response.clear();
        while (true)
        {
            if (!waitReady(fd, POLLIN, deadline))
                return false;

            auto received = recv(fd, buffer, sizeof(buffer), 0);
            if (received < 0 && (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK))
                continue;
            if (received <= 0)
                return false;

            std::string_view chunk(buffer, static_cast<std::size_t>(received));
            auto end = chunk.find('\n');
            if (end != std::string_view::npos)
                chunk = chunk.substr(0, end);
            if (chunk.size() > protocol::MAX_RESPONSE_SIZE - response.size())
                return false;
            response.append(chunk);
            if (end != std::string_view::npos)
                return true;
        }
    }
}

int main(int argc, char *argv[])
{
    if (argc != 3)
    {
        std::cerr << "Usage: pmss_client <size> <threads>\n";
        return 1;
    }

    std::string request =
        std::string("SORT ") +
        argv[1] + " " +
        argv[2];

    protocol::SortRequest parameters{};

    if (!protocol::parseRequest(request, parameters))
    {
        std::cerr << "Invalid arguments\n";
        return 1;
    }

    request += '\n';

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(8080);
    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    SocketGuard connection(connectWithRetry(serverAddress));
    if (connection.fd < 0)
    {
        std::cerr << "Unable to connect to server\n";
        return 1;
    }

    if (!sendRequest(connection.fd, request))
    {
        std::cerr << "Failed to send request or send timeout\n";
        return 1;
    }

    std::string response;
    if (!receiveResponse(connection.fd, response))
    {
        std::cerr << "Failed to receive response or response timeout\n";
        return 1;
    }

    std::istringstream stream(response);

    std::string status;
    stream >> status;

    if (status != "OK")
    {
        std::cerr << response << '\n';
        return 1;
    }

    std::size_t count;
    long long duration;

    if (!(stream >> count >> duration) ||
        count != parameters.size ||
        duration < 0)
    {
        std::cerr << "Invalid response\n";
        return 1;
    }

    std::vector<int> result;
    result.reserve(count);

    for (std::size_t i = 0; i < count; ++i)
    {
        int number;

        if (!(stream >> number))
        {
            std::cerr << "Incomplete result\n";
            return 1;
        }

        result.push_back(number);
    }

    std::string extra;

    if (stream >> extra)
    {
        std::cerr << "Unexpected response data\n";
        return 1;
    }

    bool sorted = std::is_sorted(
        result.begin(),
        result.end());

    std::cout << "Elements: " << count << '\n';
    std::cout << "Requested threads: "
              << parameters.threads << '\n';

    std::cout << "Sorting time: "
              << duration / 1000.0 << " ms\n";

    std::cout << "Sorted: "
              << (sorted ? "YES" : "NO") << '\n';

    std::cout << "First 10 elements: ";

    for (std::size_t i = 0;
         i < std::min<std::size_t>(10, result.size());
         ++i)
    {
        std::cout << result[i] << ' ';
    }

    std::cout << '\n';

    return sorted ? 0 : 1;
}