# Parallel MergeSort Server (PMSS)

**Network Programming — Course Project**  
Faculty of Mathematics and Informatics, Sofia University “St. Kliment Ohridski”  
Winter semester 2026/2027 · C++17 · Linux · Version 1.0

## 1. Project overview

PMSS is a TCP client–server application that performs parallel MergeSort on the server. The client specifies the number of integers to sort and a maximum sorting-thread budget. The server generates a deterministic pseudo-random array, sorts it, measures the sorting time and returns the complete sorted array to the client.

The project demonstrates the integration of network programming, I/O multiplexing, concurrent request processing and parallel algorithms. The main design goal is to keep network I/O responsive while CPU-intensive sorting runs outside the event loop.

Key features:

- IPv4 TCP communication with a newline-delimited text protocol.
- Reactor pattern using `poll()` and non-blocking sockets.
- A bounded, thread-safe Thread Pool for request processing.
- Sequential and parallel MergeSort with a configurable thread budget.
- Input validation, resource limits, timeouts and connection retries.
- Automated tests and reproducible performance experiments.

## 2. System architecture

The system consists of two independent processes: `pmss_client` and `pmss_server`. The server binds to `127.0.0.1:8080` and accepts connections from the local machine. The client sends one request per connection. The server returns one response and closes the connection.

```mermaid
flowchart TD
    C1[Client 1] <-->|TCP| R[Reactor - main thread]
    C2[Client 2] <-->|TCP| R
    C3[Client N] <-->|TCP| R
    R -->|Complete request| Q[Bounded task queue]
    Q --> W1[Worker 1]
    Q --> W2[Worker 2]
    W1 --> H1[Request handler and parallel MergeSort]
    W2 --> H2[Request handler and parallel MergeSort]
    H1 -.->|Future result| R
    H2 -.->|Future result| R
```

The Reactor owns all client sockets and their I/O buffers. Worker threads receive request strings, generate data, invoke the sorting algorithm and produce response strings. Workers do not access client sockets or the Reactor's connection map.

| Component | Responsibility |
| --- | --- |
| Client | Validate arguments, connect, send request, receive and validate result. |
| Reactor | Accept connections, multiplex socket events, maintain state and enforce deadlines. |
| Thread Pool | Queue and execute complete request-processing tasks. |
| Protocol | Parse and validate the application-level command and parameters. |
| Sorting library | Implement sequential and parallel MergeSort. |
| Benchmark | Measure sorting performance independently of networking. |

### 2.1. Request sequence

```mermaid
sequenceDiagram
    participant C as TCP Client
    participant R as Reactor
    participant P as Thread Pool
    participant W as Worker
    participant S as Parallel MergeSort
    C->>R: Connect and send SORT size threads + LF
    R->>R: poll(), recv(), accumulate full request
    R->>P: submit(request)
    P-->>R: future of response
    P->>W: Dispatch queued task
    W->>W: Validate request and generate array
    W->>S: Sort using requested thread budget
    S-->>W: Sorted array
    W->>W: Serialize result and elapsed time
    W-->>R: Future becomes ready
    R->>R: wait_for(0ms), get(), prepare output
    R-->>C: OK count duration values + LF
    R->>R: Close client socket
    C->>C: Validate count and ascending order
```

### 2.2. Reactor and I/O multiplexing

The listening socket and accepted client sockets operate in non-blocking mode. The server uses `fcntl()` to enable `O_NONBLOCK`. Its main event loop constructs a collection of `pollfd` entries and calls `poll()` to wait for readiness events.

- `POLLIN`: accept new connections or read incoming request bytes.
- `POLLOUT`: send pending response bytes.
- `POLLERR`, `POLLNVAL`, `POLLHUP`: handle socket failures or disconnection as appropriate for the connection state.

Each connection has its own input string, output string, write offset, future and deadline. Incoming bytes are accumulated until a newline is received. Partial writes are resumed from the saved offset; neither `recv()` nor `send()` is assumed to transfer a complete message.

The event loop checks computation futures with `wait_for(0ms)` before calling `get()`. It uses a poll timeout of 20 ms while requests are processing and 250 ms otherwise. These periodic checks allow it to collect completed computations and enforce deadlines without waiting for a worker to finish.

```mermaid
stateDiagram-v2
    [*] --> Reading: Connection accepted
    Reading --> Processing: Complete request queued
    Reading --> Writing: Request too long or submission fails
    Processing --> Writing: Future ready
    Reading --> [*]: Read deadline or disconnect
    Processing --> [*]: Processing deadline or disconnect
    Writing --> [*]: Response sent or write deadline or disconnect
```

A client that sends data slowly does not reserve a worker while the request is incomplete. Only complete requests are submitted to the pool. The Reactor's connection map is confined to the main thread, avoiding concurrent access to network state.

### 2.3. Thread Pool and synchronization

The server creates a pool of two persistent workers. A FIFO queue stores up to 16 pending tasks, excluding the tasks currently being executed.

`submit()` wraps a callable in `std::packaged_task` and returns a `std::future` for its result. Queue access and the stopping flag are protected by `std::mutex`. Idle workers wait on `std::condition_variable` with a predicate; they remove a task while holding the mutex and execute it after releasing the lock.

This design prevents simultaneous unsynchronized access to the queue and avoids holding the mutex during expensive computation. When the queue is full, submission fails rather than allowing unlimited pending work. Exceptions raised by packaged tasks are propagated through their futures. During normal pool destruction, workers are notified, remaining tasks are drained and all worker threads are joined.

Request-level concurrency and algorithm-level parallelism are separate: each worker runs one request, and the sorting algorithm may create additional threads through `std::async(std::launch::async, ...)`. It does not recursively submit work to the same pool. For two concurrent sorting requests with budgets of eight threads each, at most 16 sorting threads may be active, including the two workers, plus the main Reactor thread. The actual number can be smaller because of the size threshold. The budget is per request, not a global CPU-affinity or hardware-core limit.

## 3. Application protocol

Transport: TCP over IPv4. Endpoint: `127.0.0.1:8080`. Messages are text terminated by LF (`\n`); each connection handles one request and one response. Numeric request parameters must be positive decimal integers in the permitted ranges, separated by whitespace. Extra tokens are rejected.

### 3.1. Requests

| Format | Meaning |
| --- | --- |
| `SORT <size> <threads>\n` | Generate and sort `size` integers with a maximum thread budget of `threads`. |
| `PING\n` | Basic connectivity check. |

`size` must be between 1 and 1,000,000; `threads` must be between 1 and 8. `PING` must match exactly. The client CLI exposes the `SORT` command; `PING` can be sent using a TCP test tool.

### 3.2. Responses

| Format | Meaning |
| --- | --- |
| `OK <count> <duration_us> <value1> ... <valueN>\n` | Number of sorted integers, sorting time in microseconds, and all values in ascending order. |
| `PONG\n` | Response to `PING`. |
| `ERROR INVALID_REQUEST\n` | Unknown command, invalid parameters or oversized request. |
| `ERROR SERVER_UNAVAILABLE\n` | Task submission failed, e.g. because the queue was full. |
| `ERROR INTERNAL_ERROR\n` | Request processing or result retrieval failed. |

Illustrative exchange (values and time are examples, not measured output):

```text
Client: SORT 5 2
Server: OK 5 120 -8 -2 1 5 9
```

The server may close a connection without an error message on timeout, socket failure or exhaustion of connection capacity. Additional bytes after the first request line are not processed; pipelining is not supported.

The client checks the response status, element count, non-negative duration, valid integer values, absence of extra tokens and ascending order. It prints a summary and the first ten values (or fewer if the array is smaller). The client cannot independently prove that the values match the original server-generated array; algorithm tests and the benchmark perform that stronger comparison against `std::sort()`.

## 4. Sorting algorithms

### 4.1. Sequential MergeSort

MergeSort uses divide and conquer:

1. Return immediately for an empty or single-element array.
2. Split the input into two halves.
3. Recursively sort both halves.
4. Merge the sorted halves in linear time.

The merge operation compares the first remaining elements of each half and appends the smaller one. When one half is exhausted, the rest of the other half is appended. Equal values are taken from the left half first, making the merge stable. The input vector is not modified; a sorted vector is returned.

### 4.2. Parallel MergeSort

The parallel version follows the same algorithm but can process the two halves concurrently. The requested thread budget `p` is divided into `floor(p / 2)` for the left half and `p - floor(p / 2)` for the right half. The left half is launched with `std::async(std::launch::async, ...)`, while the calling thread sorts the right half. After both halves are ready, the calling thread merges the results.

```text
parallelMergeSort(data, p):
    if p == 0: reject invalid thread budget
    if p == 1 or size(data) < 2048:
        return sequentialMergeSort(data)
    split data into left and right
    launch parallelMergeSort(left, floor(p / 2)) asynchronously
    right = parallelMergeSort(right, p - floor(p / 2))
    left = wait for left result
    return merge(left, right)
```

The 2,048-element threshold avoids creating threads for small subproblems. The two branches use separate vectors, and `future.get()` synchronizes access before merging their results. Each sorting request uses local data and a local random number generator.

### 4.3. Complexity analysis

Let `n` be the number of elements and `p` the sorting-thread budget.

| Operation | Complexity |
| --- | --- |
| Merge two halves of total length `n` | O(n) time and O(n) output space |
| Sequential MergeSort | O(n log n) time, O(n) peak auxiliary vector storage and O(log n) recursion depth |
| Parallel MergeSort — total work | O(n log n), excluding thread-management overhead |
| Parallel MergeSort — ideal critical path | O(n), with sufficiently many threads and ignoring creation/synchronization overhead |
| Reactor polling | O(c) descriptor scanning per iteration for `c` monitored sockets |

For balanced splitting and a power-of-two budget (assuming the size threshold does not intervene), an idealized finite-budget sorting time is O(n log(n/p) + n). The first term represents sequential work in the subproblems; the second includes the sequential splitting and merging on the critical path. Actual time also includes allocations, copying, scheduling and synchronization costs.

The implementation allocates separate vectors at each recursive split. Sequential peak auxiliary storage is O(n), but parallel branches can retain ancestor vectors simultaneously. A useful upper bound for peak auxiliary vector storage is O(n(1 + log p)) when `p` is capped by the number of useful subproblems; for the fixed maximum budget of eight, it is O(n) in `n`. The network layer also holds response strings and the client holds the received array. Total allocation/copying work across recursive calls is not the same as peak memory usage.

## 5. Reliability and resource protection

| Setting | Value |
| --- | ---: |
| Server endpoint | 127.0.0.1:8080 |
| Listen backlog | 16 |
| Maximum tracked client connections | 16 |
| Thread Pool workers / pending tasks | 2 / 16 |
| Maximum request length, excluding LF | 128 bytes |
| Maximum array size | 1,000,000 integers |
| Maximum sorting-thread budget per request | 8 |
| Server read deadline | 5 s |
| Server processing deadline (includes queueing) | 60 s |
| Server write deadline | 15 s |
| Client connect timeout per attempt | 2 s |
| Maximum client connection attempts | 3 |
| Retry delay | 500 ms |
| Client send deadline | 5 s |
| Client response deadline | 80 s |
| Maximum client response length, excluding LF | 12,000,128 bytes |

The parser uses `std::from_chars()` to reject malformed, negative, zero, overflowing or out-of-range numeric tokens. Bounded message lengths and fixed-size receive buffers prevent unchecked growth of request/response buffers. No user-provided text is evaluated as a command or passed to a shell.

Network timeouts are based on `std::chrono::steady_clock`. A partial transfer does not restart the deadline. The server checks deadlines in its event loop, so enforcement is subject to scheduling and polling granularity. `EINTR`, `EAGAIN` and `EWOULDBLOCK` are handled where applicable, and `MSG_NOSIGNAL` prevents a failed send from terminating the process through `SIGPIPE`. RAII socket guards manage listening/client sockets where used, and the Reactor closes accepted descriptors when removing connections.

The client uses a non-blocking connect, verifies `SO_ERROR`, and retries failed connection attempts. It does not automatically resend a request after it has started transmitting it, avoiding accidental duplicate computation. A server processing timeout or disconnect closes the connection but does not cancel a task already queued or executing.

The server is deliberately local-only. These controls are designed for a course project, not a guarantee of security against all possible attacks.

## 6. Build and usage

### 6.1. Requirements

- Linux with POSIX networking support (`poll`, `fcntl`, sockets).
- A C++17-compatible compiler (e.g. GCC or Clang).
- CMake 3.16 or later and a supported build tool.
- Standard C++ threading support; no third-party runtime libraries are required.

On Debian/Ubuntu, the dependencies can be installed with `sudo apt install build-essential cmake`.

### 6.2. Compile and run tests

From the project root:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build --output-on-failure
```

For optimized builds and benchmarks:

```bash
cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release -j
ctest --test-dir build-release --output-on-failure
```

On older CTest versions that do not support `--test-dir`, run `(cd build && ctest --output-on-failure)` or `(cd build-release && ctest --output-on-failure)` instead.

### 6.3. Start the server and client

Terminal 1:

```bash
./build/pmss_server
```

Expected startup messages:

```text
Reactor listening on 127.0.0.1:8080
Thread pool workers: 2
```

Terminal 2:

```bash
./build/pmss_client 100000 4
```

The client displays the number of elements, requested thread count, measured sorting time in milliseconds, whether the result is sorted and a preview of the first ten elements. A successful response should display `Sorted: YES`. Use `Ctrl+C` to stop the server. If port 8080 is already occupied, stop the conflicting service or change the endpoint in both source files and rebuild.

To test concurrent requests:

```bash
./build/pmss_client 1000000 1 &
./build/pmss_client 1000000 2 &
./build/pmss_client 1000000 4 &
./build/pmss_client 1000000 8 &
wait
```

This is a concurrency demonstration, not the controlled benchmark. Each client should report a successful sorted result under normal operating conditions.

## 7. Performance evaluation

### 7.1. Experimental methodology

The independent `pmss_benchmark` executable measures only the sorting call. Data generation, reference sorting, result validation, networking and serialization are outside the timed interval. Internal vector allocations, copies, merges, and asynchronous thread creation performed by the sorting call are included.

| Parameter | Configuration |
| --- | --- |
| Array sizes | 10,000; 100,000; 1,000,000 |
| Thread budgets | 1, 2, 4, 8 |
| Measured repetitions per configuration | 5 |
| Total recorded measurements | 60 (12 configurations × 5) |
| Warm-up | One additional run per configuration (12 total) |
| Input | `std::mt19937`, seed 42, integers from -100,000 to 100,000 |
| Measurement | `std::chrono::steady_clock`, milliseconds |
| Correctness | Each result, including warm-ups, compared with `std::sort()` |

The benchmark generates one input array per size and reuses it across thread configurations. The starting thread configuration is rotated between repetitions to reduce ordering bias. It reports mean, minimum and maximum times, speedup and efficiency.

Run the benchmark using the Release build:

```bash
./build-release/pmss_benchmark
```

To save a new set of results without overwriting the checked-in measurements:

```bash
./build-release/pmss_benchmark > benchmarks/results-new.csv
```

The program also prints a hardware-concurrency hint to standard error. The original measurements below come from the repository's [`benchmarks/results.csv`](benchmarks/results.csv).

#### Experimental environment

| Component | Configuration |
| --- | --- |
| Processor | 13th Gen Intel Core i7-13620H |
| Architecture | x86_64 (64-bit) |
| Physical cores | 10 |
| Logical CPUs | 16 |
| Maximum reported CPU frequency | 4.9 GHz |
| L1 data / instruction cache (total) | 416 KiB / 448 KiB |
| L2 cache (total) | 9.5 MiB |
| L3 cache (total) | 24 MiB |
| Operating system / kernel | Linux 7.0.0-43-generic |
| Compiler | GCC / G++ 15.2.0 (Ubuntu 15.2.0-16ubuntu1) |
| C++ standard | C++17 |
| CMake | 4.5.0 |
| Build generator | Unix Makefiles |
| Build configuration | Release |
| Release compiler flags | `-O3 -DNDEBUG` |

Hardware and OS information was reported by the developer using `lscpu` and `uname -sr`; tool versions were reported using `g++ --version` and `cmake --version`. The compiler version, build generator, Release configuration and optimization flags also agree with the archived project's Release CMake cache. The existing CSV does not embed environment metadata, so the exact conditions of the original run cannot be independently established from that file alone. CPU frequency, scheduling, thermal conditions and background load may affect timings. The eight-thread budget is a software concurrency limit, not a guarantee of execution on eight physical cores.

### 7.2. Metrics

For `p` threads, with mean sequential time `T1` and mean parallel time `Tp`:

- Speedup: **S(p) = T1 / Tp**.
- Efficiency: **E(p) = 100 × S(p) / p** percent.

The thread count is a requested budget, not a measurement of CPU utilization. A one-thread benchmark calls the sequential implementation through the parallel algorithm's base case.

### 7.3. Recorded results

| Array size | Threads | Mean (ms) | Min (ms) | Max (ms) | Speedup | Efficiency |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 10,000 | 1 | 1.476 | 1.286 | 1.553 | 1.000× | 100.00% |
| 10,000 | 2 | 0.875 | 0.685 | 1.072 | 1.687× | 84.37% |
| 10,000 | 4 | 0.635 | 0.616 | 0.660 | 2.325× | 58.11% |
| 10,000 | 8 | 0.604 | 0.511 | 0.808 | 2.443× | 30.54% |
| 100,000 | 1 | 14.004 | 13.235 | 16.293 | 1.000× | 100.00% |
| 100,000 | 2 | 8.629 | 7.875 | 10.356 | 1.623× | 81.14% |
| 100,000 | 4 | 5.838 | 5.088 | 6.211 | 2.399× | 59.97% |
| 100,000 | 8 | 4.832 | 3.677 | 6.240 | 2.898× | 36.23% |
| 1,000,000 | 1 | 151.599 | 147.791 | 160.910 | 1.000× | 100.00% |
| 1,000,000 | 2 | 78.946 | 76.544 | 80.985 | 1.920× | 96.01% |
| 1,000,000 | 4 | 49.655 | 47.110 | 52.427 | 3.053× | 76.33% |
| 1,000,000 | 8 | 34.559 | 33.252 | 36.488 | 4.387× | 54.83% |

Speedup comparison (each block represents approximately 0.25×; exact values are in the table):

```text
Threads      1              2              4              8
10,000       1.00           1.69           2.32           2.44
100,000      1.00           1.62           2.40           2.90
1,000,000    1.00           1.92           3.05           4.39
Ideal        1.00           2.00           4.00           8.00

1,000,000 elements:
1 thread    ████                               1.00×
2 threads   ████████                           1.92×
4 threads   ████████████                       3.05×
8 threads   ██████████████████                 4.39×
```

For one million integers, the mean time falls from 151.599 ms to 34.559 ms with eight threads: a speedup of approximately **4.39×**, a **77.2%** reduction in execution time and **54.83%** parallel efficiency. All three recorded sizes have their lowest mean at eight threads, but the benefit of additional threads is smaller for smaller arrays. The five repetitions provide a basic empirical comparison; they do not establish statistical significance or guarantee the same performance under other workloads.

### 7.4. Amdahl's law

Amdahl's law models the ideal speedup when a fraction `alpha` of the original execution can be parallelized:

**S(p) = 1 / ((1 - alpha) + alpha / p)**

If `f = 1 - alpha` is the effective serial fraction, it can be estimated from a measured speedup:

**f = (1 / S(p) - 1 / p) / (1 - 1 / p)**

Using the recorded eight-thread measurements:

| Array size | Measured S(8) | Effective serial fraction f | Effective parallel fraction alpha | Extrapolated limit 1/f |
| ---: | ---: | ---: | ---: | ---: |
| 10,000 | 2.443× | 32.50% | 67.50% | 3.08× |
| 100,000 | 2.898× | 25.14% | 74.86% | 3.98× |
| 1,000,000 | 4.387× | 11.77% | 88.23% | 8.50× |

For example, with one million elements, `f = (1 / 4.386670 - 1 / 8) / (1 - 1 / 8) ≈ 0.1177`. Under a fixed-fraction model, the extrapolated speedup as `p` tends to infinity is approximately `1 / 0.1177 = 8.50`.

This is a fitted model, not an experimentally observed maximum or a guaranteed speedup. The effective fraction combines the influence of sequential merging and splitting, vector allocations, scheduling, synchronization, memory behavior and thread-creation costs. These effects may change with the input size and thread count. The current algorithm and protocol are also capped at eight requested threads for network requests. Larger inputs tend to amortize fixed costs better, explaining why the observed speedup is greater for one million elements.

The benchmark evaluates algorithm-level speedup, not end-to-end network latency or throughput under concurrent client load.

## 8. Testing

The project uses CTest to run four test executables. The custom `CHECK` macro remains active in Debug and Release builds, unlike standard `assert()` when `NDEBUG` is defined.

| CTest suite | Coverage |
| --- | --- |
| `MergeSortTests` | Empty and single-element inputs, duplicates, negative numbers, sorted/reverse arrays, unchanged input and comparison against a reference sort. |
| `ParallelMergeSortTests` | Edge cases, different thread budgets, invalid zero budget, unchanged input and independent concurrent calls. |
| `ThreadPoolTests` | Invalid pool size, results and exceptions, simultaneous workers, queue capacity, recovery and draining tasks on destruction. |
| `ProtocolTests` | Valid requests, boundary values, malformed numeric tokens, extra tokens and preserving output parameters after rejected requests. |

CTest applies a 30-second timeout per suite. The four suites passed a clean Release build of the source snapshot at commit `c6af32c` during documentation preparation. The benchmark separately checks the complete output against `std::sort()` on every run.

The following manual integration checks complement the unit tests:

```bash
# With server running: valid and invalid client arguments
./build/pmss_client 1 4
./build/pmss_client 1000000 8
./build/pmss_client 100 0
./build/pmss_client 1000001 4

# Optional raw TCP tests (requires netcat)
printf 'PING\n' | nc -w 3 127.0.0.1 8080
printf 'SORT 100+4\n' | nc -w 3 127.0.0.1 8080
```

Expected results: valid sorting requests succeed, invalid CLI parameters are rejected, PING returns PONG and the malformed raw request returns `ERROR INVALID_REQUEST`. With the server stopped, a valid CLI request should report up to three failed connection attempts and exit with an error.

## 9. Project structure and development stages

```text
parallel-mergesort-server/
├── CMakeLists.txt
├── README.md
├── .gitignore
├── benchmarks/
│   ├── Benchmark.cpp
│   └── results.csv
├── include/
│   ├── common/Protocol.hpp
│   ├── concurrency/ThreadPool.hpp
│   └── sorting/
│       ├── MergeSort.hpp
│       └── ParallelMergeSort.hpp
├── src/
│   ├── client/main.cpp
│   ├── server/main.cpp
│   ├── concurrency/ThreadPool.cpp
│   └── sorting/
│       ├── MergeSort.cpp
│       └── ParallelMergeSort.cpp
└── tests/
    ├── MergeSortTests.cpp
    ├── ParallelMergeSortTests.cpp
    ├── ThreadPoolTests.cpp
    ├── ProtocolTests.cpp
    └── TestCheck.hpp
```

The implementation was developed incrementally: sequential MergeSort; parallel MergeSort; Thread Pool; TCP client/server and protocol; request processing through the pool; Reactor; client reliability; performance benchmarks; and final refactoring with additional tests. Each stage is recorded in Git history. CMake builds two internal libraries and seven executables (client, server, benchmark and four test programs).

## 10. Limitations and future improvements

- The endpoint is fixed to IPv4 loopback; the current protocol has no authentication or encryption and is not intended for public network exposure.
- The connection limit, queue capacity, timeouts and sorting budgets are compile-time settings. Requests may create more total runnable threads than available hardware cores.
- There is one request per connection and the complete response is buffered in memory. Streaming results or using a binary format could reduce memory usage and serialization costs.
- Completion detection uses periodic future polling. A wake-up descriptor such as `eventfd` could reduce latency and unnecessary checks; `epoll` could improve scaling at larger connection counts.
- The final merge is sequential, and recursive allocation and thread creation add overhead. A reusable sorting executor or parallel merge could be explored.
- Client disconnects and timeouts do not cancel already submitted sorting tasks. There is no signal-driven graceful server shutdown; the pool drains tasks during normal destruction, not necessarily when the process is interrupted.
- The benchmark does not include network latency, concurrent-request throughput or memory consumption. Additional integration and load tests would extend coverage.

## 11. Conclusion

PMSS combines a non-blocking Reactor for network events, a bounded Thread Pool for independent request processing and a budget-controlled parallel MergeSort algorithm. The separation of I/O from computation allows the server to track multiple client connections without dedicating a worker to every idle socket. The recorded experiments demonstrate a maximum measured speedup of approximately 4.39× on one million integers using an eight-thread budget. Validation, timeouts, retry logic and automated tests support the reliability of the implementation within its intended local environment.
