#pragma once
#include <string>
#include <vector>
#include <chrono>
#include <sstream>

// ── Redirection Trigger Mode (DCRMS_SR_04) ─────────────────────────────────
enum class RedirectMode {
    NONE             = 0,
    ABSOLUTE_OVERRIDE = 1,   // Always redirect
    RESPONSE_TIMEOUT  = 2,   // Redirect if no ack within timeout_ms
    RESOURCE_OCCUPIED = 3    // Redirect if node is busy
};

static inline std::string redirectModeStr(RedirectMode m) {
    switch (m) {
        case RedirectMode::NONE:              return "NONE";
        case RedirectMode::ABSOLUTE_OVERRIDE: return "ABSOLUTE_OVERRIDE";
        case RedirectMode::RESPONSE_TIMEOUT:  return "RESPONSE_TIMEOUT";
        case RedirectMode::RESOURCE_OCCUPIED: return "RESOURCE_OCCUPIED";
    }
    return "NONE";
}

static inline RedirectMode strToRedirectMode(const std::string& s) {
    if (s == "ABSOLUTE_OVERRIDE") return RedirectMode::ABSOLUTE_OVERRIDE;
    if (s == "RESPONSE_TIMEOUT")  return RedirectMode::RESPONSE_TIMEOUT;
    if (s == "RESOURCE_OCCUPIED") return RedirectMode::RESOURCE_OCCUPIED;
    return RedirectMode::NONE;
}

// ── Node Status ─────────────────────────────────────────────────────────────
enum class NodeStatus { AVAILABLE, BUSY, UNAVAILABLE };

static inline std::string nodeStatusStr(NodeStatus s) {
    switch (s) {
        case NodeStatus::AVAILABLE:   return "AVAILABLE";
        case NodeStatus::BUSY:        return "BUSY";
        case NodeStatus::UNAVAILABLE: return "UNAVAILABLE";
    }
    return "AVAILABLE";
}

static inline NodeStatus strToNodeStatus(const std::string& s) {
    if (s == "BUSY")        return NodeStatus::BUSY;
    if (s == "UNAVAILABLE") return NodeStatus::UNAVAILABLE;
    return NodeStatus::AVAILABLE;
}

// ── Core Domain Object ───────────────────────────────────────────────────────
struct NodeInfo {
    std::string  nodeId;
    std::string  host;
    int          port          = 0;
    std::string  passwordHash; // SHA256-like hex (simple impl)
    NodeStatus   status        = NodeStatus::AVAILABLE;
    RedirectMode redirectMode  = RedirectMode::NONE;
    std::string  redirectTarget;   // nodeId to redirect to
    int          timeoutMs     = 3000;
    bool         active        = true;   // enrolled vs de-enrolled
    long long    enrolledAt    = 0;      // epoch seconds

    // Serialize to flat-file CSV line
    std::string serialize() const {
        std::ostringstream oss;
        oss << nodeId << "|"
            << host   << "|"
            << port   << "|"
            << passwordHash << "|"
            << nodeStatusStr(status) << "|"
            << redirectModeStr(redirectMode) << "|"
            << redirectTarget << "|"
            << timeoutMs << "|"
            << (active ? "1" : "0") << "|"
            << enrolledAt;
        return oss.str();
    }

    // Deserialize from flat-file line
    static NodeInfo deserialize(const std::string& line) {
        NodeInfo ni;
        std::istringstream iss(line);
        std::string tok;
        std::vector<std::string> parts;
        while (std::getline(iss, tok, '|')) parts.push_back(tok);
        if (parts.size() < 10) return ni;
        ni.nodeId         = parts[0];
        ni.host           = parts[1];
        ni.port           = std::stoi(parts[2]);
        ni.passwordHash   = parts[3];
        ni.status         = strToNodeStatus(parts[4]);
        ni.redirectMode   = strToRedirectMode(parts[5]);
        ni.redirectTarget = parts[6];
        ni.timeoutMs      = std::stoi(parts[7]);
        ni.active         = (parts[8] == "1");
        ni.enrolledAt     = std::stoll(parts[9]);
        return ni;
    }
};