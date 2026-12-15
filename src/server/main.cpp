#include "common/SocketIO.hpp"
#include "common/Protocol.hpp"
#include "sorting/ParallelMergeSort.hpp"

#include <vector>
#include <random>
#include <chrono>
#include <sstream>
#include <exception>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

#include <iostream>
#include <string>
#include <cstdio>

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

int main()
{
    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);

    if (serverSocket == -1)
    {
        std::perror("socket");
        return 1;
    }

    int option = 1;

    if (setsockopt(
            serverSocket,
            SOL_SOCKET,
            SO_REUSEADDR,
            &option,
            sizeof(option)) == -1)
    {
        std::perror("setsockopt");
        close(serverSocket);
        return 1;
    }

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(8080);
    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(
            serverSocket,
            reinterpret_cast<sockaddr *>(&serverAddress),
            sizeof(serverAddress)) == -1)
    {
        std::perror("bind");
        close(serverSocket);
        return 1;
    }

    if (listen(serverSocket, 16) == -1)
    {
        std::perror("listen");
        close(serverSocket);
        return 1;
    }

    std::cout << "Server listening on 127.0.0.1:8080\n";

    while (true)
    {
        int clientSocket = accept(
            serverSocket, nullptr, nullptr);

        if (clientSocket == -1)
        {
            if (errno == EINTR)
                continue;

            std::perror("accept");
            break;
        }

        std::cout << "Client connected\n";

        std::string request;

        if (network::readLine(clientSocket, request))
        {
            std::cout << "Received: " << request << '\n';

            auto response = handleRequest(request);

            if (!network::sendAll(clientSocket, response))
            {
                std::cerr << "Failed to send response\n";
            }
        }
        else
        {
            network::sendAll(
                clientSocket,
                "ERROR INVALID_REQUEST\n");
        }

        close(clientSocket);

        std::cout << "Client disconnected\n";
    }

    close(serverSocket);

    return 0;
}
