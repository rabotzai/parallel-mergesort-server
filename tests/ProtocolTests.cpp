#include "common/Protocol.hpp"
#include "TestCheck.hpp"

#include <iostream>
#include <string>

int main()
{
    for (const auto& text : {"SORT 1 1", "SORT 1000000 8", "SORT 100 4", "SORT\t100  4"})
    {
        protocol::SortRequest request{};
        CHECK(protocol::parseRequest(text, request));
        CHECK(request.size >= 1 && request.size <= protocol::MAX_ARRAY_SIZE);
        CHECK(request.threads >= 1 && request.threads <= protocol::MAX_THREADS);
    }

    protocol::SortRequest request{};
    CHECK(protocol::parseRequest("SORT 1000000 8", request));
    CHECK(request.size == 1000000 && request.threads == 8);

    for (const auto& text : {"", "PING", "sort 100 4", "SORT", "SORT 100",
                            "SORT 100 4 extra", "SORT 100+4", "SORT 100 +4",
                            "SORT +100 4", "SORT -100 4", "SORT 100 -4",
                            "SORT 0 4", "SORT 100 0", "SORT 1000001 4",
                            "SORT 100 9", "SORT 1.5 4", "SORT 1e3 4",
                            "SORT 100 4x", "SORT 0x10 4",
                            "SORT 999999999999999999999999999999 4"})
    {
        CHECK(!protocol::parseRequest(text, request));
        // A failed parse must not modify the caller's request.
        CHECK(request.size == 1000000 && request.threads == 8);
    }

    std::cout << "All protocol tests passed!\n";
}
