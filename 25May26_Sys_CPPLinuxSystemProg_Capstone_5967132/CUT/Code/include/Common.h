#pragma once

// ══════════════════════════════════════════════════════════════
//  DCRMS — Dynamic Connection Routing & Management System
//  Common.h : Shared types, constants, includes
// ══════════════════════════════════════════════════════════════

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <map>
#include <set>
#include <thread>
#include <mutex>
#include <chrono>
#include <cstring>
#include <cstdlib>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

// ── Network constants ──────────────────────────────────────────
constexpr int  SERVER_PORT  = 9090;
constexpr int  BUFFER_SIZE  = 1024;
constexpr int  BACKLOG      = 10;

// ── Node state literals ────────────────────────────────────────
const std::string AVAILABLE = "AVAILABLE";
const std::string BUSY      = "BUSY";
const std::string BLOCKED   = "BLOCKED";

// ── Redirect policy modes ──────────────────────────────────────
//   GLOBAL   : always redirect ALL incoming messages
//   LOCAL    : redirect only when node state is BUSY  (default)
//   DISABLED : never redirect — deliver directly
//   TIMEOUT  : redirect when the node has not sent any message
//              within timeoutSeconds (SR_04 Response Timeout mode)
const std::string POLICY_GLOBAL   = "GLOBAL";
const std::string POLICY_LOCAL    = "LOCAL";
const std::string POLICY_DISABLED = "DISABLED";
const std::string POLICY_TIMEOUT  = "TIMEOUT";

// Default silence window before a TIMEOUT redirect fires (seconds)
constexpr int DEFAULT_TIMEOUT_SECS = 30;

// ── Storage paths ──────────────────────────────────────────────
const std::string NODES_FILE     = "storage/nodes.dat";
const std::string ADMIN_FILE     = "storage/admins.dat";
const std::string BLOCK_FILE     = "storage/blocked.dat";
const std::string TEMP_FILE      = "storage/temp.dat";
const std::string SESSION_FILE   = "storage/session_logs.dat";
const std::string TELEMETRY_FILE = "storage/telemetry_logs.dat";
const std::string ROUTING_FILE   = "storage/routing_policy.conf";

// ── Node record ────────────────────────────────────────────────
//  nodes.dat: nodeID  nodeName  password  state  redirectTarget  redirectPolicy  timeoutSeconds
struct NodeRecord {
    int         nodeID         = 0;
    std::string nodeName;
    std::string password;
    std::string state          = AVAILABLE;
    int         redirectTarget = 0;
    std::string redirectPolicy = POLICY_LOCAL;  // GLOBAL | LOCAL | DISABLED | TIMEOUT
    int         timeoutSeconds = DEFAULT_TIMEOUT_SECS;
    int         socketFD       = -1;
    bool        connected      = false;
    // Runtime-only: last time this node sent any command (for TIMEOUT policy)
    std::chrono::steady_clock::time_point lastActivity =
        std::chrono::steady_clock::now();
};

// ── Admin record ───────────────────────────────────────────────
struct AdminRecord {
    std::string username;
    std::string password;
    bool        valid = false;
};

// ── Console UI helpers ─────────────────────────────────────────
namespace UI {

inline void divider(char ch = '=', int len = 60) {
    std::cout << "  ";
    for (int i = 0; i < len; i++) std::cout << ch;
    std::cout << "\n";
}

inline void header(const std::string &title) {
    std::cout << "\n";
    divider('=');
    std::cout << "  " << title << "\n";
    divider('=');
}

inline void subHeader(const std::string &title) {
    std::cout << "\n";
    divider('-');
    std::cout << "  " << title << "\n";
    divider('-');
}

inline void ok(const std::string &msg) {
    std::cout << "\n  [ OK ]  " << msg << "\n";
}

inline void warn(const std::string &msg) {
    std::cout << "\n  [WARN]  " << msg << "\n";
}

inline void err(const std::string &msg) {
    std::cout << "\n  [FAIL]  " << msg << "\n";
}

inline void msg(const std::string &msg) {
    std::cout << "\n  [FAIL]  " << msg << "\n";
}

inline void info(const std::string &msg) {
    std::cout << "  " << msg << "\n";
}

inline void blank() {
    std::cout << "\n";
}

inline void prompt(const std::string &label) {
    std::cout << "  " << label << " : ";
}

inline void sectionTitle(const std::string &t) {
    std::cout << "\n  \033[1m" << t << "\033[0m\n";
}

} // namespace UI
