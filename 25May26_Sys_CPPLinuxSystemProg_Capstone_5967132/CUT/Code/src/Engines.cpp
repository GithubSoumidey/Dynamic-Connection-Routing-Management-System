// ════════════════════════════════════════════════════════════
//  Engines.cpp — RoutingEngine, RedirectEngine,
//                StateController, SessionManager
// ════════════════════════════════════════════════════════════
#include "../include/RoutingEngine.h"
#include "../include/RedirectEngine.h"
#include "../include/StateController.h"
#include "../include/SessionManager.h"

// ── RoutingEngine ─────────────────────────────────────────────
//  DCRMS_SR_04 / SR_06  —  Four redirect policy modes:
//
//   GLOBAL   : always redirect to the configured target,
//              regardless of the node's current state.
//   LOCAL    : redirect only when the target node is BUSY
//              (original behaviour; the default policy).
//   DISABLED : never redirect; deliver directly to the target
//              even if it is BUSY.
//   TIMEOUT  : redirect when the node has not responded within
//              its configured timeoutSeconds window (SR_04 —
//              "Response Timeout" trigger mode).
//
//  Chain following: if the redirect target is itself triggered,
//  the engine continues hopping until it finds a deliverable
//  node, hits POLICY_DISABLED, or detects a cycle.
//  MAX_REDIRECT_HOPS caps the chain to prevent infinite loops.

static constexpr int MAX_REDIRECT_HOPS = 10;

// Helper: returns true when a TIMEOUT-policy node has been
// silent longer than its configured timeoutSeconds window.
static bool isTimedOut(const NodeRecord &node) {
    if (node.redirectPolicy != POLICY_TIMEOUT) return false;
    auto elapsed = std::chrono::steady_clock::now() - node.lastActivity;
    auto elapsedSecs =
        std::chrono::duration_cast<std::chrono::seconds>(elapsed).count();
    return elapsedSecs >= static_cast<long long>(node.timeoutSeconds);
}

int RoutingEngine::getRedirectNode(
    std::map<int, NodeRecord> &nodes, int targetID)
{
    std::set<int> visited;          // cycle detection
    int current = targetID;

    for (int hop = 0; hop < MAX_REDIRECT_HOPS; ++hop) {

        auto it = nodes.find(current);
        if (it == nodes.end()) return current;   // node offline — caller handles

        const NodeRecord &node = it->second;

        // Mark visited to detect cycles
        if (visited.count(current)) {
            Logger::log(LOG_ADVISORY,
                "[REDIRECT LOOP]  Cycle detected at Node "
                + std::to_string(current) + ". Breaking chain.");
            return current;
        }
        visited.insert(current);

        int redir = node.redirectTarget;

        // ── GLOBAL: always redirect ───────────────────────────
        if (node.redirectPolicy == POLICY_GLOBAL) {
            if (redir != 0 && nodes.find(redir) != nodes.end()) {
                Logger::log(LOG_OPERATIONAL,
                    "[REDIRECT HOP]  Node " + std::to_string(current)
                    + "  (GLOBAL)  ->  Node " + std::to_string(redir));
                current = redir;
                continue;
            }
            return current;
        }

        // ── LOCAL: redirect only when BUSY ────────────────────
        if (node.redirectPolicy == POLICY_LOCAL) {
            if (node.state == BUSY &&
                redir != 0 &&
                nodes.find(redir) != nodes.end()) {
                Logger::log(LOG_OPERATIONAL,
                    "[REDIRECT HOP]  Node " + std::to_string(current)
                    + "  (LOCAL/BUSY)  ->  Node " + std::to_string(redir));
                current = redir;
                continue;
            }
            return current;
        }

        // ── TIMEOUT: redirect when node has been silent ───────
        // SR_04 "Response Timeout" trigger mode.
        if (node.redirectPolicy == POLICY_TIMEOUT) {
            if (isTimedOut(node) &&
                redir != 0 &&
                nodes.find(redir) != nodes.end()) {
                Logger::log(LOG_OPERATIONAL,
                    "[REDIRECT HOP]  Node " + std::to_string(current)
                    + "  (TIMEOUT/" + std::to_string(node.timeoutSeconds)
                    + "s)  ->  Node " + std::to_string(redir));
                current = redir;
                continue;
            }
            return current;
        }

        // ── DISABLED: deliver directly, no further hops ───────
        return current;
    }

    // Exceeded hop limit
    Logger::log(LOG_ADVISORY,
        "[REDIRECT LIMIT]  Max hops (" + std::to_string(MAX_REDIRECT_HOPS)
        + ") reached. Delivering to Node " + std::to_string(current));
    return current;
}

// ── RedirectEngine ────────────────────────────────────────────
void RedirectEngine::redirect(int source, int target) {
    Logger::log(LOG_OPERATIONAL,
        "[REDIRECT ENGINE]  Node " + std::to_string(source)
        + "  ->  Node " + std::to_string(target));
}

// ── StateController ───────────────────────────────────────────
void StateController::setState(NodeRecord &node,
                                const std::string &state) {
    node.state = state;
}

// ── SessionManager ────────────────────────────────────────────
void SessionManager::createSession(int source, int target,
                                    const std::string &status) {
    sessionData.saveSession(source, target, status);
}
