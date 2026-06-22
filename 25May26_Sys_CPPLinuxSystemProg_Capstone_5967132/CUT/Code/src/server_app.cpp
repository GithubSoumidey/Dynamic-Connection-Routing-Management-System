// ══════════════════════════════════════════════════════════════
//  DCRMS — server_app.cpp
//  Central Routing Engine  —  DCRMS_SR_01/02/04/05/06/07/08
//
//  SR_04: Four Redirection Trigger Modes:
//    • GLOBAL   — Absolute Override (always redirect)
//    • LOCAL    — Resource Occupied (redirect when BUSY)
//    • TIMEOUT  — Response Timeout (redirect when node silent)
//    • DISABLED — Never redirect
//
//  SR_08: Telemetry log with millisecond timestamps,
//         heartbeat thread writing periodic [HEARTBEAT] entries,
//         and [TIMEOUT DISCONNECT] log when a node goes silent.
//
//  Handshake: nodeID  nodeName  password
// ══════════════════════════════════════════════════════════════
#include "../include/Common.h"
#include "../include/DataManager.h"
#include "../include/Logger.h"
#include "../include/RoutingEngine.h"
#include "../include/RedirectEngine.h"
#include "../include/SessionManager.h"

// ── Server globals ─────────────────────────────────────────────
std::map<int, NodeRecord> activeNodes;
std::mutex                nodeMutex;
DataManager               dataManager;
RoutingEngine             routingEngine;
RedirectEngine            redirectEngine;
SessionManager            sessionManager;

static void persistNode(const NodeRecord &node) {
    dataManager.updateNode(node);
}

static void printServerBanner() {
    std::cout << "\n\n";
    UI::divider('=');
    std::cout << "       DCRMS  —  Dynamic Connection Routing & Management System\n";
    std::cout << "                         ROUTING ENGINE  (SERVER)\n";
    UI::divider('=');
    std::cout << "\n";
}

// ─────────────────────────────────────────────────────────────
//  SR_08: Heartbeat thread
//  Writes a [HEARTBEAT] entry every 60 seconds for each
//  connected node, and detects TIMEOUT-policy nodes that have
//  gone silent beyond their configured window.
// ─────────────────────────────────────────────────────────────
static void heartbeatThread() {
    while (true) {
        std::this_thread::sleep_for(std::chrono::seconds(60));

        std::lock_guard<std::mutex> lock(nodeMutex);

        if (activeNodes.empty()) {
            Logger::log(LOG_OPERATIONAL, "[HEARTBEAT]  No nodes connected.");
            continue;
        }

        for (auto &[id, node] : activeNodes) {
            Logger::log(LOG_OPERATIONAL,
                "[HEARTBEAT]  Node " + std::to_string(id)
                + " (" + node.nodeName + ")"
                + "  State: " + node.state
                + "  Policy: " + node.redirectPolicy);

            // SR_04 / SR_08: detect timed-out TIMEOUT-policy nodes
            if (node.redirectPolicy == POLICY_TIMEOUT) {
                auto elapsed =
                    std::chrono::steady_clock::now() - node.lastActivity;
                auto secs =
                    std::chrono::duration_cast<std::chrono::seconds>(elapsed)
                        .count();
                if (secs >= static_cast<long long>(node.timeoutSeconds)) {
                    Logger::log(LOG_ADVISORY,
                        "[TIMEOUT DISCONNECT]  Node " + std::to_string(id)
                        + " (" + node.nodeName + ")"
                        + " has been silent for " + std::to_string(secs)
                        + "s (limit: " + std::to_string(node.timeoutSeconds)
                        + "s). Redirect policy will activate on next inbound.");
                }
            }
        }
    }
}

// ─────────────────────────────────────────────────────────────
//  Per-client thread
// ─────────────────────────────────────────────────────────────
void handleClient(int clientSocket) {

    char buffer[BUFFER_SIZE];

    // ── Step 1: Handshake ─────────────────────────────────────
    memset(buffer, 0, BUFFER_SIZE);
    ssize_t bytes = recv(clientSocket, buffer, BUFFER_SIZE, 0);
    if (bytes <= 0) { close(clientSocket); return; }

    std::stringstream ss(buffer);
    std::string firstToken;
    ss >> firstToken;

    // ── Fast-path: admin control commands ────────────────────
    //   KICK_NODE  <id>
    //   ADMIN_SET  <id>  STATE    <AVAILABLE|BUSY>
    //   ADMIN_SET  <id>  REDIRECT <targetID>
    //   ADMIN_SET  <id>  POLICY   <GLOBAL|LOCAL|DISABLED|TIMEOUT>
    //   ADMIN_SET  <id>  TIMEOUT  <seconds>
    //   ADMIN_MSG  <id>  <text…>

    if (firstToken == "KICK_NODE") {
        int targetID; ss >> targetID;
        {
            std::lock_guard<std::mutex> lock(nodeMutex);
            auto it = activeNodes.find(targetID);
            if (it != activeNodes.end()) {
                std::string kickMsg =
                    "ADMIN: You have been blocked and disconnected by the administrator.";
                send(it->second.socketFD,
                     kickMsg.c_str(), kickMsg.size(), 0);
                shutdown(it->second.socketFD, SHUT_RDWR);
                close(it->second.socketFD);
                activeNodes.erase(it);
                Logger::log(LOG_OPERATIONAL,
                    "[ADMIN KICK]  Node " + std::to_string(targetID)
                    + " forcefully disconnected.");
            }
        }
        send(clientSocket, "OK", 2, 0);
        close(clientSocket);
        return;
    }

    if (firstToken == "ADMIN_SET") {
        int targetID; ss >> targetID;
        std::string field, value; ss >> field;
        std::getline(ss, value);
        if (!value.empty() && value[0] == ' ') value.erase(0, 1);

        {
            std::lock_guard<std::mutex> lock(nodeMutex);
            auto it = activeNodes.find(targetID);
            if (it != activeNodes.end()) {
                if (field == "STATE") {
                    it->second.state = value;
                    std::string notice =
                        "ADMIN: Your state has been set to " + value
                        + " by the administrator.";
                    send(it->second.socketFD,
                         notice.c_str(), notice.size(), 0);
                    Logger::log(LOG_OPERATIONAL,
                        "[ADMIN SET STATE]  Node "
                        + std::to_string(targetID) + " -> " + value);
                } else if (field == "REDIRECT") {
                    int rID = std::stoi(value);
                    it->second.redirectTarget = rID;
                    std::string notice =
                        "ADMIN: Your redirect target has been set to Node "
                        + value + " by the administrator.";
                    send(it->second.socketFD,
                         notice.c_str(), notice.size(), 0);
                    Logger::log(LOG_OPERATIONAL,
                        "[ADMIN SET REDIRECT]  Node "
                        + std::to_string(targetID) + " -> " + value);
                } else if (field == "POLICY") {
                    it->second.redirectPolicy = value;
                    std::string notice =
                        "ADMIN: Your redirect policy has been set to "
                        + value + " by the administrator.";
                    send(it->second.socketFD,
                         notice.c_str(), notice.size(), 0);
                    Logger::log(LOG_OPERATIONAL,
                        "[ADMIN SET POLICY]  Node "
                        + std::to_string(targetID) + " -> " + value);
                } else if (field == "TIMEOUT") {
                    int secs = std::stoi(value);
                    it->second.timeoutSeconds = secs;
                    std::string notice =
                        "ADMIN: Your timeout window has been set to "
                        + value + "s by the administrator.";
                    send(it->second.socketFD,
                         notice.c_str(), notice.size(), 0);
                    Logger::log(LOG_OPERATIONAL,
                        "[ADMIN SET TIMEOUT]  Node "
                        + std::to_string(targetID) + " -> " + value + "s");
                }
                // Persist the updated record
                dataManager.updateNode(it->second);
            }
        }
        send(clientSocket, "OK", 2, 0);
        close(clientSocket);
        return;
    }

    if (firstToken == "ADMIN_MSG") {
        int targetID; ss >> targetID;
        std::string message;
        std::getline(ss, message);
        if (!message.empty() && message[0] == ' ') message.erase(0, 1);

        {
            std::lock_guard<std::mutex> lock(nodeMutex);

            if (activeNodes.find(targetID) == activeNodes.end()) {
                std::string err = "ERR: Node not connected.";
                send(clientSocket, err.c_str(), err.size(), 0);
                close(clientSocket);
                return;
            }

            int finalTarget = routingEngine.getRedirectNode(activeNodes, targetID);

            if (finalTarget == targetID &&
                activeNodes[targetID].redirectPolicy == POLICY_LOCAL &&
                activeNodes[targetID].state == BUSY) {
                Logger::log(LOG_ADVISORY,
                    "[ADMIN MSG BUSY]  Node " + std::to_string(targetID)
                    + " is BUSY with no redirect target configured.");
                send(clientSocket,
                     "ERR: Node is BUSY and no redirect target is configured.", 54, 0);
                close(clientSocket);
                return;
            }

            if (activeNodes.find(finalTarget) == activeNodes.end()) {
                Logger::log(LOG_ADVISORY,
                    "[ADMIN MSG ROUTE FAIL]  Redirect target Node "
                    + std::to_string(finalTarget) + " is offline.");
                send(clientSocket, "ERR: Redirect target is offline.", 31, 0);
                close(clientSocket);
                return;
            }

            if (finalTarget != targetID) {
                redirectEngine.redirect(targetID, finalTarget);
                Logger::log(LOG_OPERATIONAL,
                    "[ADMIN MSG REROUTED]  Node " + std::to_string(targetID)
                    + " (policy: " + activeNodes[targetID].redirectPolicy
                    + ")  ->  Node " + std::to_string(finalTarget));
            }

            std::string out = "MSG from ADMIN : " + message;
            send(activeNodes[finalTarget].socketFD, out.c_str(), out.size(), 0);

            Logger::log(LOG_OPERATIONAL,
                "[ADMIN MSG]  -> Node " + std::to_string(finalTarget)
                + (finalTarget != targetID
                   ? "  (redirected from Node " + std::to_string(targetID)
                     + " — " + activeNodes[targetID].redirectPolicy + " policy)"
                   : ""));

            send(clientSocket, "OK", 2, 0);
        }
        close(clientSocket);
        return;
    }

    // Re-parse: firstToken is nodeID (numeric string)
    NodeRecord node;
    node.nodeID = std::stoi(firstToken);
    ss >> node.nodeName >> node.password;

    // ── Duplicate node ID check ───────────────────────────────
    {
        std::lock_guard<std::mutex> lock(nodeMutex);
        if (activeNodes.find(node.nodeID) != activeNodes.end()) {
            Logger::log(LOG_ADVISORY,
                "[DUPLICATE]  Node " + std::to_string(node.nodeID)
                + " (" + node.nodeName + ") attempted duplicate connection — REFUSED.");
            std::string msg = "ERR: Node ID " + std::to_string(node.nodeID)
                              + " is already connected. Duplicate connections are not allowed.";
            send(clientSocket, msg.c_str(), msg.size(), 0);
            close(clientSocket);
            return;
        }
    }

    // ── Block check ───────────────────────────────────────────
    if (dataManager.isBlocked(node.nodeID)) {
        Logger::log(LOG_ADVISORY,
            "[BLOCKED]  Node " + std::to_string(node.nodeID)
            + " (" + node.nodeName + ") attempted connection — REFUSED.");
        std::string msg = "ERR: Your node has been blocked by the administrator.";
        send(clientSocket, msg.c_str(), msg.size(), 0);
        close(clientSocket);
        return;
    }

    // ── Restore persisted state + policy ──────────────────────
    NodeRecord persisted;
    if (dataManager.getNode(node.nodeID, persisted)) {
        node.state          = (persisted.state == BLOCKED)
                                ? AVAILABLE : persisted.state;
        node.redirectTarget = persisted.redirectTarget;
        node.redirectPolicy = persisted.redirectPolicy;
        node.timeoutSeconds = persisted.timeoutSeconds;
    } else {
        node.state          = AVAILABLE;
        node.redirectTarget = 0;
        node.redirectPolicy = POLICY_LOCAL;
        node.timeoutSeconds = DEFAULT_TIMEOUT_SECS;
    }

    node.socketFD    = clientSocket;
    node.connected   = true;
    node.lastActivity = std::chrono::steady_clock::now();

    {
        std::lock_guard<std::mutex> lock(nodeMutex);
        activeNodes[node.nodeID] = node;
    }
    dataManager.saveNode(node);

    Logger::log(LOG_OPERATIONAL,
        "[CONNECT]  Node " + std::to_string(node.nodeID)
        + " (" + node.nodeName + ")  online."
        + "  State: " + node.state
        + "  Policy: " + node.redirectPolicy
        + (node.redirectPolicy == POLICY_TIMEOUT
           ? "  Timeout: " + std::to_string(node.timeoutSeconds) + "s"
           : ""));

    send(clientSocket, "REGISTERED", 10, 0);

    // ── Step 2: Command loop ───────────────────────────────────
    while (true) {

        memset(buffer, 0, BUFFER_SIZE);
        bytes = recv(clientSocket, buffer, BUFFER_SIZE, 0);

        if (bytes <= 0) {
            Logger::log(LOG_OPERATIONAL,
                "[DISCONNECT]  Node " + std::to_string(node.nodeID)
                + " (" + node.nodeName + ")  offline.");
            {
                std::lock_guard<std::mutex> lock(nodeMutex);
                activeNodes.erase(node.nodeID);
            }
            close(clientSocket);
            return;
        }

        // SR_04 / SR_08: update last-activity timestamp on every command
        {
            std::lock_guard<std::mutex> lock(nodeMutex);
            auto it = activeNodes.find(node.nodeID);
            if (it != activeNodes.end())
                it->second.lastActivity = std::chrono::steady_clock::now();
        }
        node.lastActivity = std::chrono::steady_clock::now();

        std::string       request(buffer);
        std::stringstream msg(request);
        std::string       command;
        msg >> command;

        // ── STATUS <AVAILABLE|BUSY> ───────────────────────────
        if (command == "STATUS") {
            std::string state; msg >> state;
            {
                std::lock_guard<std::mutex> lock(nodeMutex);
                node.state = state;
                activeNodes[node.nodeID].state = state;
            }
            persistNode(node);
            Logger::log(LOG_OPERATIONAL,
                "[STATE]  Node " + std::to_string(node.nodeID)
                + "  ->  " + state);
            std::string ack = "State updated to " + state + ".";
            send(clientSocket, ack.c_str(), ack.size(), 0);

        // ── REDIRECT <targetID> ───────────────────────────────
        } else if (command == "REDIRECT") {
            int redirectID; msg >> redirectID;
            {
                std::lock_guard<std::mutex> lock(nodeMutex);
                node.redirectTarget = redirectID;
                activeNodes[node.nodeID].redirectTarget = redirectID;
            }
            persistNode(node);
            dataManager.savePolicy(node.nodeID, redirectID,
                                   node.redirectPolicy);
            Logger::log(LOG_OPERATIONAL,
                "[REDIRECT SET]  Node " + std::to_string(node.nodeID)
                + "  target ->  Node " + std::to_string(redirectID));
            std::string ack = "Redirect target set to Node "
                              + std::to_string(redirectID) + ".";
            send(clientSocket, ack.c_str(), ack.size(), 0);

        // ── POLICY <GLOBAL|LOCAL|DISABLED|TIMEOUT> ────────────
        } else if (command == "POLICY") {
            std::string pol; msg >> pol;
            if (pol != POLICY_GLOBAL   &&
                pol != POLICY_LOCAL    &&
                pol != POLICY_DISABLED &&
                pol != POLICY_TIMEOUT) {
                std::string err =
                    "ERR: Invalid policy. Use GLOBAL, LOCAL, DISABLED, or TIMEOUT.";
                send(clientSocket, err.c_str(), err.size(), 0);
                continue;
            }
            {
                std::lock_guard<std::mutex> lock(nodeMutex);
                node.redirectPolicy = pol;
                activeNodes[node.nodeID].redirectPolicy = pol;
            }
            persistNode(node);
            dataManager.savePolicy(node.nodeID,
                                   node.redirectTarget, pol);
            Logger::log(LOG_OPERATIONAL,
                "[POLICY SET]  Node " + std::to_string(node.nodeID)
                + "  policy ->  " + pol);
            std::string ack = "Redirect policy set to " + pol + ".";
            send(clientSocket, ack.c_str(), ack.size(), 0);

        // ── TIMEOUT <seconds> — set the silence window (TIMEOUT policy)
        } else if (command == "TIMEOUT") {
            int secs; msg >> secs;
            if (secs < 1) {
                std::string err = "ERR: Timeout must be >= 1 second.";
                send(clientSocket, err.c_str(), err.size(), 0);
                continue;
            }
            {
                std::lock_guard<std::mutex> lock(nodeMutex);
                node.timeoutSeconds = secs;
                activeNodes[node.nodeID].timeoutSeconds = secs;
            }
            persistNode(node);
            Logger::log(LOG_OPERATIONAL,
                "[TIMEOUT SET]  Node " + std::to_string(node.nodeID)
                + "  timeout ->  " + std::to_string(secs) + "s");
            std::string ack = "Timeout window set to "
                              + std::to_string(secs) + " seconds.";
            send(clientSocket, ack.c_str(), ack.size(), 0);

        // ── MESSAGE <targetID> <text> ─────────────────────────
        } else if (command == "MESSAGE") {
            int targetID; msg >> targetID;
            std::string message;
            std::getline(msg, message);
            if (!message.empty() && message[0] == ' ')
                message.erase(0, 1);

            if (targetID == node.nodeID) {
                send(clientSocket,
                     "ERR: Cannot send a message to yourself.", 39, 0);
                continue;
            }

            int finalTarget;
            {
                std::lock_guard<std::mutex> lock(nodeMutex);

                if (activeNodes.find(targetID) == activeNodes.end()) {
                    Logger::log(LOG_ADVISORY,
                        "[NOT FOUND]  Target Node "
                        + std::to_string(targetID) + " is not online.");
                    send(clientSocket,
                         "ERR: Target node is not connected.", 34, 0);
                    continue;
                }

                // Policy-aware routing (DCRMS_SR_06)
                finalTarget = routingEngine.getRedirectNode(
                    activeNodes, targetID);

                // Guard: LOCAL policy, node is BUSY, but no redirect target
                if (finalTarget == targetID &&
                    activeNodes[targetID].redirectPolicy == POLICY_LOCAL &&
                    activeNodes[targetID].state == BUSY) {
                    Logger::log(LOG_ADVISORY,
                        "[BUSY NO REDIRECT]  Node " + std::to_string(targetID)
                        + " is BUSY with no redirect target configured.");
                    send(clientSocket,
                         "ERR: Node is BUSY and no redirect target is configured.",
                         54, 0);
                    continue;
                }

                if (finalTarget != targetID) {
                    redirectEngine.redirect(targetID, finalTarget);
                    Logger::log(LOG_OPERATIONAL,
                        "[REROUTED]  Node " + std::to_string(targetID)
                        + " (policy: "
                        + activeNodes[targetID].redirectPolicy
                        + ")  ->  Node " + std::to_string(finalTarget));
                }

                if (activeNodes.find(finalTarget) == activeNodes.end()) {
                    Logger::log(LOG_ADVISORY,
                        "[ROUTE FAIL]  Redirect target Node "
                        + std::to_string(finalTarget) + " is offline.");
                    send(clientSocket,
                         "ERR: Redirect target is offline.", 31, 0);
                    continue;
                }

                std::string out =
                    "MSG from Node " + std::to_string(node.nodeID)
                    + " (" + node.nodeName + ")  :  " + message;
                send(activeNodes[finalTarget].socketFD,
                     out.c_str(), out.size(), 0);
            }

            sessionManager.createSession(node.nodeID, finalTarget, "ROUTED");
            Logger::log(LOG_OPERATIONAL,
                "[ROUTED]  Node " + std::to_string(node.nodeID)
                + "  ->  Node " + std::to_string(finalTarget));

            std::string ack =
                "Message delivered to Node " + std::to_string(finalTarget)
                + (finalTarget != targetID
                   ? "  (redirected from Node "
                     + std::to_string(targetID) + " — "
                     + activeNodes[targetID].redirectPolicy + " policy)"
                   : "");
            send(clientSocket, ack.c_str(), ack.size(), 0);

        // ── KICK_NODE <targetID>  (admin control command) ─────
        } else if (command == "KICK_NODE") {
            int targetID; msg >> targetID;
            {
                std::lock_guard<std::mutex> lock(nodeMutex);
                activeNodes.erase(node.nodeID);
                auto it = activeNodes.find(targetID);
                if (it != activeNodes.end()) {
                    std::string kickMsg =
                        "ADMIN: You have been blocked and disconnected by the administrator.";
                    send(it->second.socketFD,
                         kickMsg.c_str(), kickMsg.size(), 0);
                    shutdown(it->second.socketFD, SHUT_RDWR);
                    close(it->second.socketFD);
                    activeNodes.erase(it);
                    Logger::log(LOG_OPERATIONAL,
                        "[ADMIN KICK]  Node " + std::to_string(targetID)
                        + " forcefully disconnected.");
                }
            }
            close(clientSocket);
            return;

        // ── Unknown ───────────────────────────────────────────
        } else {
            Logger::log(LOG_ADVISORY,
                "[UNKNOWN CMD]  Node " + std::to_string(node.nodeID)
                + "  :  " + command);
        }
    }
}

// ─────────────────────────────────────────────────────────────
//  main
// ─────────────────────────────────────────────────────────────
int main() {

    system("mkdir -p storage");
    Logger::setVerbosity(LOG_TRACE);
    printServerBanner();

    // SR_08: start the heartbeat background thread
    std::thread hb(heartbeatThread);
    hb.detach();

    int serverSocket = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket < 0) {
        UI::err("socket() failed. Cannot start server.");
        return 1;
    }

    int opt = 1;
    setsockopt(serverSocket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    sockaddr_in serverAddr{};
    serverAddr.sin_family      = AF_INET;
    serverAddr.sin_port        = htons(SERVER_PORT);
    serverAddr.sin_addr.s_addr = INADDR_ANY;

    if (bind(serverSocket, (sockaddr*)&serverAddr, sizeof(serverAddr)) < 0) {
        UI::err("bind() failed on port " + std::to_string(SERVER_PORT)
                + ". Port may already be in use.");
        return 1;
    }

    listen(serverSocket, BACKLOG);

    Logger::log(LOG_OPERATIONAL,
        "[SERVER START]  DCRMS Routing Engine listening on port "
        + std::to_string(SERVER_PORT));

    UI::ok("Server is running. Waiting for node connections ...");
    std::cout << "\n";

    while (true) {
        sockaddr_in clientAddr{};
        socklen_t   len = sizeof(clientAddr);
        int clientSocket = accept(serverSocket,
                                  (sockaddr*)&clientAddr, &len);
        if (clientSocket < 0) continue;
        std::thread t(handleClient, clientSocket);
        t.detach();
    }

    close(serverSocket);
    return 0;
}
