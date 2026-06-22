#pragma once
#include "Common.h"

// ════════════════════════════════════════════════════════════
//  DataManager.h — DCRMS_SR_01
//  nodes.dat: nodeID  nodeName  password  state  redirectTarget  redirectPolicy
// ════════════════════════════════════════════════════════════

class DataManager {
public:
    // ── Node CRUD ──────────────────────────────────────────────
    void saveNode   (const NodeRecord &node);
    void updateNode (const NodeRecord &node);
    bool removeNode (int nodeID);
    bool getNode    (int nodeID, NodeRecord &out);
    void showNodes  ();

    // ── Log helpers ────────────────────────────────────────────
    void saveSession(int source, int target, const std::string &status);
    void savePolicy (int nodeID, int redirectTarget,
                     const std::string &policy);

    // ── Block / unblock ────────────────────────────────────────
    void blockNode  (int nodeID);
    void unblockNode(int nodeID);
    bool isBlocked  (int nodeID);
    void showBlocked();
};
