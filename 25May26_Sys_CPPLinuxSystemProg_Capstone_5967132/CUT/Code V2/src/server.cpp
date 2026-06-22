// ── DCRMS Server ─────────────────────────────────────────────────────────────
#include "Logger.h"
#include "FlatFileDB.h"
#include "RoutingEngine.h"
#include "TelemetryLog.h"
#include "ThreadPool.h"
#include "ClientHandler.h"
#include "MessageStore.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <csignal>
#include <cstring>
#include <atomic>
#include <thread>
#include <chrono>
#include <iostream>
#include <stdexcept>

static std::atomic<bool> gRunning{true};
static void sigHandler(int) { gRunning = false; }

int main(int argc, char* argv[]) {
    int port     = (argc > 1) ? std::stoi(argv[1]) : 9900;
    int nWorkers = (argc > 2) ? std::stoi(argv[2]) : 8;

    Logger::instance().init("logs/server.log", LogLevel::TRACE);
    TelemetryLog::instance().init("logs/telemetry.log");
    MessageStore::instance().init("data/messages.db");

    LOG_OPERATIONAL("Server", "DCRMS Server starting on port " + std::to_string(port));

    FlatFileDB db("data/registry.db");
    RoutingEngine::instance().init(&db);

    int serverFd = socket(AF_INET, SOCK_STREAM, 0);
    if (serverFd < 0) { LOG_CRITICAL("Server","socket() failed"); return 1; }

    int opt = 1;
    setsockopt(serverFd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port        = htons(port);

    if (bind(serverFd, (sockaddr*)&addr, sizeof(addr)) < 0) {
        LOG_CRITICAL("Server", "bind() failed: " + std::string(strerror(errno)));
        close(serverFd); return 1;
    }
    if (listen(serverFd, 64) < 0) {
        LOG_CRITICAL("Server", "listen() failed");
        close(serverFd); return 1;
    }

    LOG_OPERATIONAL("Server", "Listening. Workers=" + std::to_string(nWorkers));

    std::signal(SIGINT,  sigHandler);
    std::signal(SIGTERM, sigHandler);

    ThreadPool pool(nWorkers);

    std::thread heartbeatThread([&db]() {
        while (gRunning) {
            std::this_thread::sleep_for(std::chrono::seconds(10));
            if (!gRunning) break;
            TelemetryLog::instance().record(TelemetryEvent::HEARTBEAT, "SERVER", "",
                "nodes=" + std::to_string(db.size()));
            LOG_TRACE("Heartbeat", "tick nodes=" + std::to_string(db.size()));
        }
    });

    fd_set readSet;
    timeval tv{};
    while (gRunning) {
        FD_ZERO(&readSet);
        FD_SET(serverFd, &readSet);
        tv.tv_sec = 1; tv.tv_usec = 0;
        int sel = select(serverFd + 1, &readSet, nullptr, nullptr, &tv);
        if (sel <= 0) continue;

        sockaddr_in clientAddr{};
        socklen_t   addrLen = sizeof(clientAddr);
        int clientFd = accept(serverFd, (sockaddr*)&clientAddr, &addrLen);
        if (clientFd < 0) continue;

        std::string clientIp = inet_ntoa(clientAddr.sin_addr);
        LOG_ADVISORY("Server", "Accepted connection from " + clientIp);

        pool.enqueue([clientFd, &db]() {
            ClientHandler handler(clientFd, &db);
            handler.run();
        });
    }

    LOG_OPERATIONAL("Server", "Shutting down...");
    close(serverFd);
    heartbeatThread.join();
    LOG_OPERATIONAL("Server", "Server stopped.");
    return 0;
}