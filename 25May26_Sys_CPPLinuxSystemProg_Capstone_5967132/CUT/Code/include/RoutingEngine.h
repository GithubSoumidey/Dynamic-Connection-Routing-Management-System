#pragma once
#include "Common.h"
#include <set>

// ─────────────────────────────────────────────
//  RoutingEngine.h
//  Evaluates redirect targets — DCRMS_SR_04/06
// ─────────────────────────────────────────────

class RoutingEngine {
public:
    // Returns the final target node ID after following the
    // redirect chain.  Hops until an AVAILABLE node is found,
    // POLICY_DISABLED stops the chain, a cycle is detected,
    // or MAX_REDIRECT_HOPS is reached.
    int getRedirectNode(std::map<int, NodeRecord> &nodes,
                        int targetID);
};
