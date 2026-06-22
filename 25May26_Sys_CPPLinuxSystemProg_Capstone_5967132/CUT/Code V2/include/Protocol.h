#pragma once
// ── DCRMS Wire Protocol ─────────────────────────────────────────────────────
// All messages are newline-terminated text frames:
//   COMMAND [SPACE] ARG1 [SPACE] ARG2 ... \n
//
// Commands (Client → Server):
//   ENROLL   <nodeId> <host> <port> <passwordHash>
//   DEENROLL <nodeId> <passwordHash>
//   SETSTATUS  <nodeId> <passwordHash> <AVAILABLE|BUSY|UNAVAILABLE>
//   SETREDIR   <nodeId> <passwordHash> <NONE|ABSOLUTE_OVERRIDE|RESPONSE_TIMEOUT|RESOURCE_OCCUPIED> <targetNodeId> <timeoutMs>
//   CONNECT  <srcNodeId> <dstNodeId>     (initiate session)
//   HEARTBEAT <nodeId>
//   QUIT
//
// Commands (Server → Client / responses):
//   OK <detail>
//   ERR <code> <detail>
//   REDIRECT <targetNodeId> <host> <port>
//   ACCEPT   <detail>
//   NODEINFO <serialized NodeInfo>
//   TELEMETRY <serialized TelemetryRecord>

#include <string>
#include <sstream>
#include <vector>

struct Message {
    std::string command;
    std::vector<std::string> args;

    static Message parse(const std::string& raw) {
        Message m;
        std::istringstream iss(raw);
        std::string tok;
        bool first = true;
        while (std::getline(iss, tok, ' ')) {
            if (tok.empty()) continue;
            if (first) { m.command = tok; first = false; }
            else        m.args.push_back(tok);
        }
        return m;
    }

    std::string serialize() const {
        std::string out = command;
        for (auto& a : args) out += " " + a;
        out += "\n";
        return out;
    }

    std::string arg(size_t i, const std::string& def = "") const {
        return i < args.size() ? args[i] : def;
    }
};

// ── Simple hash (for demo – NOT cryptographic) ───────────────────────────────
#include <functional>
static inline std::string simpleHash(const std::string& input) {
    size_t h = std::hash<std::string>{}(input);
    std::ostringstream oss;
    oss << std::hex << h;
    return oss.str();
}