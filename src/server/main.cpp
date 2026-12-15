#include "common/Protocol.hpp"
#include "sorting/ParallelMergeSort.hpp"
#include "concurrency/ThreadPool.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>

#include <cerrno>
#include <cstdio>
#include <chrono>
#include <future>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

std::string handleRequest(const std::string &message)
{
    if (message == "PING")
        return "PONG\n";

    protocol::SortRequest request{};

    if (!protocol::parseRequest(message, request))
        return "ERROR INVALID_REQUEST\n";

    try
    {
        std::mt19937 generator(42);

        std::uniform_int_distribution<int> distribution(
            -100000, 100000);

        std::vector<int> data(request.size);

        for (auto &number : data)
            number = distribution(generator);

        auto start = std::chrono::steady_clock::now();

        auto result = sorting::parallelMergeSort(
            data,
            request.threads);

        auto end = std::chrono::steady_clock::now();

        auto duration =
            std::chrono::duration_cast<
                std::chrono::microseconds>(end - start)
                .count();

        std::ostringstream response;

        response << "OK "
                 << result.size() << ' '
                 << duration;

        for (int number : result)
            response << ' ' << number;

        response << '\n';

        return response.str();
    }
    catch (const std::exception &)
    {
        return "ERROR INTERNAL_ERROR\n";
    }
}
namespace
{
    using Clock = std::chrono::steady_clock;
    using namespace std::chrono_literals;

    constexpr std::size_t MAX_CLIENTS = 16;
    constexpr std::size_t MAX_REQUEST_SIZE = 128;

    bool setNonBlocking(int fd)
    {
        int flags = fcntl(fd, F_GETFL, 0);
        return flags != -1 &&
               fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
    }

    bool wouldBlock()
    {
        return errno == EAGAIN || errno == EWOULDBLOCK;
    }

    enum class State
    {
        Reading,
        Processing,
        Writing
    };

    struct Client
    {
        State state = State::Reading;
        std::string input;
        std::string output;
        std::size_t sent = 0;
        std::future<std::string> result;
        Clock::time_point deadline = Clock::now() + 5s;
    };

    struct SocketGuard
    {
        int fd;
        ~SocketGuard() { close(fd); }
    };

    class Reactor
    {
    public:
        explicit Reactor(int listener) : listener(listener) {}

        ~Reactor()
        {
            for (const auto &entry : clients)
                close(entry.first);
        }

        bool run()
        {
            while (true)
            {
                updateClients();

                std::vector<pollfd> descriptors;
                descriptors.reserve(clients.size() + 1);
                descriptors.push_back({listener, POLLIN, 0});
                bool processing = false;

                for (const auto &[fd, client] : clients)
                {
                    short events = 0;
                    if (client.state == State::Reading)
                        events = POLLIN;
                    else if (client.state == State::Writing)
                        events = POLLOUT;
                    else
                        processing = true;

                    descriptors.push_back({fd, events, 0});
                }

                // Periodically check computation results and deadlines.
                int ready = poll(descriptors.data(), descriptors.size(),
                                 processing ? 20 : 250);
                if (ready == -1)
                {
                    if (errno == EINTR)
                        continue;
                    std::perror("poll");
                    return false;
                }

                if (descriptors[0].revents & (POLLERR | POLLHUP | POLLNVAL))
                    return false;

                // Process existing clients before accepting new descriptors.
                for (std::size_t i = 1; i < descriptors.size(); ++i)
                {
                    const auto &event = descriptors[i];
                    if (event.revents != 0)
                        handleEvent(event.fd, event.revents);
                }

                if (descriptors[0].revents & POLLIN)
                    acceptClients();
            }
        }

    private:
        int listener;
        concurrency::ThreadPool pool{2};
        std::unordered_map<int, Client> clients;

        void disconnect(int fd)
        {
            close(fd);
            clients.erase(fd);
        }

        void acceptClients()
        {
            // Bound the work per event loop iteration.
            for (std::size_t i = 0; i < MAX_CLIENTS; ++i)
            {
                int fd = accept(listener, nullptr, nullptr);
                if (fd == -1)
                {
                    if (errno == EINTR)
                        continue;
                    if (!wouldBlock())
                        std::perror("accept");
                    return;
                }

                if (clients.size() >= MAX_CLIENTS || !setNonBlocking(fd))
                {
                    close(fd);
                    continue;
                }

                try
                {
                    clients.try_emplace(fd);
                }
                catch (...)
                {
                    close(fd);
                    throw;
                }
            }
        }

        void startWriting(Client &client, std::string response)
        {
            client.output = std::move(response);
            client.sent = 0;
            client.state = State::Writing;
            client.deadline = Clock::now() + 15s;
        }

        void submitRequest(Client &client)
        {
            try
            {
                // The worker owns a copy of the request, never the socket.
                client.result = pool.submit([request = std::move(client.input)]()
                                            { return handleRequest(request); });
                client.state = State::Processing;
                client.deadline = Clock::now() + 60s;
            }
            catch (const std::exception &)
            {
                startWriting(client, "ERROR SERVER_UNAVAILABLE\n");
            }
        }

        bool readRequest(int fd, Client &client)
        {
            char buffer[4096];
            auto received = recv(fd, buffer, sizeof(buffer), 0);

            if (received == 0)
                return false;
            if (received == -1)
                return errno == EINTR || wouldBlock();

            for (ssize_t i = 0; i < received; ++i)
            {
                if (buffer[i] == '\n')
                {
                    submitRequest(client);
                    return true;
                }
                if (client.input.size() >= MAX_REQUEST_SIZE)
                {
                    startWriting(client, "ERROR INVALID_REQUEST\n");
                    return true;
                }
                client.input.push_back(buffer[i]);
            }
            return true;
        }

        bool writeResponse(int fd, Client &client)
        {
            auto sent = send(fd, client.output.data() + client.sent,
                             client.output.size() - client.sent,
                             MSG_NOSIGNAL);
            if (sent == -1)
                return errno == EINTR || wouldBlock();
            if (sent == 0)
                return false;

            client.sent += static_cast<std::size_t>(sent);
            // Close after sending the single complete response.
            return client.sent < client.output.size();
        }

        void handleEvent(int fd, short events)
        {
            auto it = clients.find(fd);
            if (it == clients.end())
                return;
            Client &client = it->second;

            if (Clock::now() >= client.deadline ||
                (events & (POLLERR | POLLNVAL)))
            {
                disconnect(fd);
                return;
            }

            if (client.state == State::Reading &&
                (events & (POLLIN | POLLHUP)))
            {
                if (!readRequest(fd, client))
                    disconnect(fd);
            }
            else if (client.state == State::Writing && (events & POLLOUT))
            {
                if (!writeResponse(fd, client))
                    disconnect(fd);
            }
            else if (events & POLLHUP)
            {
                disconnect(fd);
            }
        }

        void updateClients()
        {
            for (auto it = clients.begin(); it != clients.end();)
            {
                Client &client = it->second;
                if (Clock::now() >= client.deadline)
                {
                    close(it->first);
                    it = clients.erase(it);
                    continue;
                }

                if (client.state == State::Processing &&
                    client.result.wait_for(0ms) == std::future_status::ready)
                {
                    try
                    {
                        startWriting(client, client.result.get());
                    }
                    catch (const std::exception &)
                    {
                        startWriting(client, "ERROR INTERNAL_ERROR\n");
                    }
                }
                ++it;
            }
        }
    };
}

int main()
{
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket == -1)
    {
        std::perror("socket");
        return 1;
    }
    SocketGuard guard{serverSocket};

    int option = 1;
    if (setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR,
                   &option, sizeof(option)) == -1)
    {
        std::perror("setsockopt");
        return 1;
    }

    sockaddr_in serverAddress{};
    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(8080);
    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(serverSocket, reinterpret_cast<sockaddr *>(&serverAddress),
             sizeof(serverAddress)) == -1)
    {
        std::perror("bind");
        return 1;
    }
    if (listen(serverSocket, 16) == -1)
    {
        std::perror("listen");
        return 1;
    }
    if (!setNonBlocking(serverSocket))
    {
        std::perror("fcntl");
        return 1;
    }

    std::cout << "Reactor listening on 127.0.0.1:8080\n";
    std::cout << "Thread pool workers: 2\n";

    try
    {
        Reactor reactor(serverSocket);
        return reactor.run() ? 0 : 1;
    }
    catch (const std::exception &error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
