#include "common/SocketIO.hpp"
#include "common/Protocol.hpp"

#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>

#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <algorithm>
#include <cstdio>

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

    int clientSocket = socket(
        AF_INET, SOCK_STREAM, 0);

    if (clientSocket == -1)
    {
        std::perror("socket");
        return 1;
    }

    sockaddr_in serverAddress{};

    serverAddress.sin_family = AF_INET;
    serverAddress.sin_port = htons(8080);
    serverAddress.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (connect(
            clientSocket,
            reinterpret_cast<sockaddr *>(&serverAddress),
            sizeof(serverAddress)) == -1)
    {
        std::perror("connect");
        close(clientSocket);
        return 1;
    }

    if (!network::sendAll(clientSocket, request))
    {
        std::cerr << "Failed to send request\n";
        close(clientSocket);
        return 1;
    }

    std::string response;

    if (!network::readLine(
            clientSocket,
            response,
            protocol::MAX_RESPONSE_SIZE))
    {
        std::cerr << "Failed to receive response\n";
        close(clientSocket);
        return 1;
    }

    close(clientSocket);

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
