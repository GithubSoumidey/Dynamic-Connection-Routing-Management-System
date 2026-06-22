// ── DCRMS Client (Node Endpoint) ─────────────────────────────────────────────
// Added: SEND, INBOX, INBOX_UNREAD, SENT, MSG_READ, MSG_DELETE, MSG_COUNT
//
// Usage: dcrms_client <server_host> <server_port> [myNodeId] [myPassword]
//   If nodeId and password are given, you get a personalised prompt.

#include "Logger.h"
#include "Protocol.h"

#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <cstring>
#include <iostream>
#include <string>
#include <sstream>
#include <thread>
#include <atomic>
#include <chrono>

class DiagnosticModule {
public:
    void setLevel(const std::string& lvl) {
        if      (lvl == "CRITICAL")    Logger::instance().setLevel(LogLevel::CRITICAL);
        else if (lvl == "OPERATIONAL") Logger::instance().setLevel(LogLevel::OPERATIONAL);
        else if (lvl == "ADVISORY")    Logger::instance().setLevel(LogLevel::ADVISORY);
        else if (lvl == "TRACE")       Logger::instance().setLevel(LogLevel::TRACE);
        else std::cout << "Unknown level: " << lvl << "\n";
    }
};

struct Connection {
    int fd = -1;

    bool connect(const std::string& host, int port) {
        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return false;
        struct hostent* he = gethostbyname(host.c_str());
        if (!he) { close(fd); fd = -1; return false; }
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port   = htons(port);
        memcpy(&addr.sin_addr, he->h_addr_list[0], he->h_length);
        if (::connect(fd, (sockaddr*)&addr, sizeof(addr)) < 0) {
            close(fd); fd = -1; return false;
        }
        return true;
    }

    bool send(const std::string& msg) {
        std::string out = msg;
        if (out.back() != '\n') out += '\n';
        return ::send(fd, out.c_str(), out.size(), 0) > 0;
    }

    std::string recvLine() {
        std::string line;
        char c;
        while (::recv(fd, &c, 1, 0) == 1) {
            if (c == '\n') break;
            if (c != '\r') line += c;
        }
        return line;
    }

    void recvUntilEnd(const std::string& endMarker) {
        while (true) {
            std::string l = recvLine();
            std::cout << "  " << l << "\n";
            if (l.rfind(endMarker, 0) == 0) break;
            if (l.rfind("ERR", 0) == 0)     break;
        }
    }

    void close_() { if (fd >= 0) { close(fd); fd = -1; } }
    ~Connection() { close_(); }
};

static std::atomic<bool> hbRunning{false};
static std::string        hbNodeId;

void heartbeatLoop(const std::string& host, int port, const std::string& nodeId) {
    while (hbRunning) {
        std::this_thread::sleep_for(std::chrono::seconds(15));
        if (!hbRunning) break;
        Connection c;
        if (c.connect(host, port)) {
            c.recvLine();
            c.send("HEARTBEAT " + nodeId);
            LOG_TRACE("HeartbeatThread", c.recvLine());
            c.send("QUIT");
        }
    }
}

// ── Simple message sender helper ─────────────────────────────────────────────
// Encodes spaces in message body as %20 for wire protocol
static std::string encodeMsg(const std::string& s) {
    std::string out;
    for (char c : s) {
        if (c == ' ') out += "%20";
        else          out += c;
    }
    return out;
}

int main(int argc, char* argv[]) {
    std::string host     = (argc > 1) ? argv[1] : "127.0.0.1";
    int         port     = (argc > 2) ? std::stoi(argv[2]) : 9900;
    std::string myNodeId = (argc > 3) ? argv[3] : "";
    std::string myPass   = (argc > 4) ? argv[4] : "";

    Logger::instance().init("logs/client.log", LogLevel::OPERATIONAL);
    DiagnosticModule diag;

    std::cout << "╔══════════════════════════════════════════════╗\n";
    std::cout << "║        DCRMS Node Client v2.0                ║\n";
    std::cout << "║  Server: " << host << ":" << port;
    if (!myNodeId.empty())
        std::cout << "  Node: " << myNodeId;
    std::cout << "\n╚══════════════════════════════════════════════╝\n\n";

    std::cout << "── Connection Commands ──────────────────────────\n"
              << "  ENROLL <nodeId> <host> <port> <password>\n"
              << "  DEENROLL <nodeId> <password>\n"
              << "  SETSTATUS <nodeId> <password> <AVAILABLE|BUSY|UNAVAILABLE>\n"
              << "  SETREDIR <nodeId> <password> <mode> <targetId> <timeoutMs>\n"
              << "  CONNECT <srcId> <dstId>\n"
              << "\n── Messaging Commands ───────────────────────────\n"
              << "  SEND <fromNode> <password> <toNode> <message text>\n"
              << "  INBOX <nodeId> <password>\n"
              << "  INBOX_UNREAD <nodeId> <password>\n"
              << "  SENT <nodeId> <password>\n"
              << "  MSG_COUNT <nodeId> <password>\n"
              << "  MSG_READ <nodeId> <password> <msgId>\n"
              << "  MSG_DELETE <nodeId> <password> <msgId>\n"
              << "\n── Shortcut Commands (requires --node and --pass args) ──\n"
              << "  QUICKSEND <toNode> <message text>\n"
              << "  QUICKINBOX\n"
              << "\n── Admin / Util ──────────────────────────────────\n"
              << "  ADMIN_LIST | ADMIN_REMOVE <id> | ADMIN_PURGE\n"
              << "  TELEMETRY [n] | HEARTBEAT <nodeId>\n"
              << "  SETLOGLEVEL CRITICAL|OPERATIONAL|ADVISORY|TRACE\n"
              << "  STARTHB <nodeId> | STOPHB | QUIT\n\n";

    std::string line;
    std::string prompt = myNodeId.empty() ? "dcrms> " : "[" + myNodeId + "]> ";

    while (true) {
        std::cout << prompt;
        if (!std::getline(std::cin, line)) break;
        if (line.empty()) continue;

        // ── Local-only commands ───────────────────────────────────────────
        if (line.rfind("SETLOGLEVEL ", 0) == 0) {
            diag.setLevel(line.substr(12)); continue;
        }
        if (line.rfind("STARTHB ", 0) == 0) {
            hbNodeId  = line.substr(8);
            hbRunning = true;
            std::thread(heartbeatLoop, host, port, hbNodeId).detach();
            std::cout << "  Heartbeat started for " << hbNodeId << "\n";
            continue;
        }
        if (line == "STOPHB") {
            hbRunning = false;
            std::cout << "  Heartbeat stopped.\n"; continue;
        }
        if (line == "QUIT" || line == "EXIT") {
            hbRunning = false;
            std::cout << "  Goodbye.\n"; break;
        }

        // ── Shortcut: QUICKSEND <toNode> <message> ────────────────────────
        if (line.rfind("QUICKSEND ", 0) == 0 && !myNodeId.empty()) {
            std::string rest = line.substr(10);
            auto sp = rest.find(' ');
            if (sp == std::string::npos) {
                std::cout << "  Usage: QUICKSEND <toNode> <message>\n"; continue;
            }
            std::string toNode = rest.substr(0, sp);
            std::string body   = rest.substr(sp + 1);
            line = "SEND " + myNodeId + " " + myPass + " " + toNode
                 + " " + encodeMsg(body);
        }

        // ── Shortcut: QUICKINBOX ──────────────────────────────────────────
        if (line == "QUICKINBOX" && !myNodeId.empty()) {
            line = "INBOX " + myNodeId + " " + myPass;
        }

        // ── Send to server ────────────────────────────────────────────────
        Connection conn;
        if (!conn.connect(host, port)) {
            std::cout << "  [ERROR] Cannot connect to server "
                      << host << ":" << port << "\n"; continue;
        }
        conn.recvLine(); // banner

        conn.send(line);
        std::string resp = conn.recvLine();
        std::cout << "  << " << resp << "\n";

        // Handle multi-line responses
        if      (resp.rfind("OK LIST_START",   0) == 0) conn.recvUntilEnd("OK LIST_END");
        else if (resp.rfind("OK TEL_START",    0) == 0) conn.recvUntilEnd("OK TEL_END");
        else if (resp.rfind("OK INBOX_START",  0) == 0) conn.recvUntilEnd("OK INBOX_END");
        else if (resp.rfind("OK SENT_START",   0) == 0) conn.recvUntilEnd("OK SENT_END");

        conn.send("QUIT");
        conn.recvLine();
    }

    return 0;
}