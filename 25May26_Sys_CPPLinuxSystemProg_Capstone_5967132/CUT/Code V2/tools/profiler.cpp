// ── DCRMS Profiler Tool ───────────────────────────────────────────────────────
// Connects to the DCRMS server and benchmarks:
//   - Enrollment throughput
//   - CONNECT/session resolution latency (p50/p95/p99)
//   - Concurrent connection throughput via multiple threads
//
// Usage: dcrms_profiler <host> <port> [numNodes] [numConnects] [numThreads]

#include "Protocol.h"
#include "Logger.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <chrono>
#include <algorithm>
#include <numeric>
#include <iomanip>
#include <atomic>

using Clock = std::chrono::high_resolution_clock;
using Us    = std::chrono::microseconds;

// ── Socket helper ─────────────────────────────────────────────────────────────
static int connectToServer(const std::string& host, int port) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct hostent* he = gethostbyname(host.c_str());
    if (!he) { close(fd); return -1; }
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(port);
    memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);
    if (::connect(fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        close(fd); return -1;
    }
    return fd;
}

static std::string sendRecv(int fd, const std::string& cmd) {
    std::string out = cmd + "\n";
    ::send(fd, out.c_str(), out.size(), 0);
    std::string line;
    char c;
    while (::recv(fd, &c, 1, 0) == 1) {
        if (c == '\n') break;
        if (c != '\r') line += c;
    }
    return line;
}

static void recvBanner(int fd) {
    char c;
    std::string line;
    while (::recv(fd, &c, 1, 0) == 1) {
        if (c == '\n') break;
    }
}

// ── Stats helper ──────────────────────────────────────────────────────────────
struct Stats {
    std::vector<long long> samples;

    void add(long long us) { samples.push_back(us); }

    void print(const std::string& label) const {
        if (samples.empty()) { std::cout << label << ": no data\n"; return; }
        auto s = samples;
        std::sort(s.begin(), s.end());
        double avg = (double)std::accumulate(s.begin(), s.end(), 0LL) / s.size();
        auto p50 = s[s.size() * 50 / 100];
        auto p95 = s[s.size() * 95 / 100];
        auto p99 = s[s.size() * 99 / 100];
        std::cout << std::fixed << std::setprecision(1)
                  << "  " << label << ":\n"
                  << "    count=" << s.size()
                  << "  avg=" << avg << "µs"
                  << "  p50=" << p50 << "µs"
                  << "  p95=" << p95 << "µs"
                  << "  p99=" << p99 << "µs"
                  << "  min=" << s.front() << "µs"
                  << "  max=" << s.back() << "µs\n";
    }
};

int main(int argc, char* argv[]) {
    std::string host      = (argc > 1) ? argv[1] : "127.0.0.1";
    int         port      = (argc > 2) ? std::stoi(argv[2]) : 9900;
    int         numNodes  = (argc > 3) ? std::stoi(argv[3]) : 20;
    int         numConns  = (argc > 4) ? std::stoi(argv[4]) : 100;
    int         numThread = (argc > 5) ? std::stoi(argv[5]) : 4;

    Logger::instance().init("logs/profiler.log", LogLevel::OPERATIONAL);
    std::cout << "══════════════════════════════════════════\n";
    std::cout << "  DCRMS Profiler  " << host << ":" << port << "\n";
    std::cout << "  nodes=" << numNodes << "  connects=" << numConns
              << "  threads=" << numThread << "\n";
    std::cout << "══════════════════════════════════════════\n\n";

    // ── Phase 1: Enrollment benchmark ─────────────────────────────────────
    std::cout << "[Phase 1] Enrolling " << numNodes << " nodes...\n";
    Stats enrollStats;
    for (int i = 0; i < numNodes; ++i) {
        std::string nid = "prof_node_" + std::to_string(i);
        int fd = connectToServer(host, port);
        if (fd < 0) { std::cerr << "  connect failed\n"; continue; }
        recvBanner(fd);
        auto t0 = Clock::now();
        std::string resp = sendRecv(fd,
            "ENROLL " + nid + " 127.0.0.1 " + std::to_string(8000 + i) + " pass123");
        auto t1 = Clock::now();
        enrollStats.add(std::chrono::duration_cast<Us>(t1 - t0).count());
        sendRecv(fd, "QUIT");
        close(fd);
    }
    enrollStats.print("Enroll latency");

    // ── Phase 2: Concurrent CONNECT benchmark ─────────────────────────────
    std::cout << "\n[Phase 2] " << numConns << " CONNECT requests across "
              << numThread << " threads...\n";

    std::vector<Stats> perThreadStats(numThread);
    std::vector<std::thread> threads;
    std::atomic<int> done{0};

    auto t2start = Clock::now();
    for (int t = 0; t < numThread; ++t) {
        threads.emplace_back([&, t]() {
            int perT = numConns / numThread;
            for (int i = 0; i < perT; ++i) {
                std::string src = "prof_node_" + std::to_string(i % numNodes);
                std::string dst = "prof_node_" + std::to_string((i + 1) % numNodes);
                int fd = connectToServer(host, port);
                if (fd < 0) continue;
                recvBanner(fd);
                auto ta = Clock::now();
                sendRecv(fd, "CONNECT " + src + " " + dst);
                auto tb = Clock::now();
                perThreadStats[t].add(std::chrono::duration_cast<Us>(tb - ta).count());
                sendRecv(fd, "QUIT");
                close(fd);
            }
            done++;
        });
    }
    for (auto& th : threads) th.join();
    auto t2end = Clock::now();
    double totalSec = std::chrono::duration<double>(t2end - t2start).count();
    double throughput = numConns / totalSec;

    // Merge per-thread stats
    Stats merged;
    for (auto& s : perThreadStats)
        for (auto v : s.samples) merged.add(v);
    merged.print("CONNECT latency");
    std::cout << std::fixed << std::setprecision(1)
              << "  Throughput: " << throughput << " req/s\n";

    // ── Phase 3: ADMIN_LIST benchmark ─────────────────────────────────────
    std::cout << "\n[Phase 3] ADMIN_LIST timing...\n";
    Stats listStats;
    for (int i = 0; i < 5; ++i) {
        int fd = connectToServer(host, port);
        if (fd < 0) continue;
        recvBanner(fd);
        auto ta = Clock::now();
        ::send(fd, "ADMIN_LIST\n", 11, 0);
        // drain response
        std::string buf; char c;
        while (::recv(fd, &c, 1, 0) == 1) {
            buf += c;
            if (buf.find("OK LIST_END") != std::string::npos) break;
        }
        auto tb = Clock::now();
        listStats.add(std::chrono::duration_cast<Us>(tb - ta).count());
        sendRecv(fd, "QUIT");
        close(fd);
    }
    listStats.print("ADMIN_LIST latency");

    std::cout << "\n[Profiler] Done.\n";
    return 0;
}