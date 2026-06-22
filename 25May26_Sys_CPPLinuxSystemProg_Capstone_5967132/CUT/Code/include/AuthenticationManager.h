#pragma once
#include "Common.h"

// ════════════════════════════════════════════════════════════
//  AuthenticationManager.h
//  Node auth  : nodeID + password  (DCRMS_SR_02)
//  Admin auth : username + password (separate admin store)
// ════════════════════════════════════════════════════════════

class AuthenticationManager {
public:
    // ── Node auth : returns full record; nodeID==0 on failure ──
    NodeRecord  getNodeByCredentials(int nodeID,
                                     const std::string &password);

    // ── Admin auth : returns AdminRecord; valid==false on fail ─
    AdminRecord getAdmin(const std::string &username,
                         const std::string &password);

    // ── Seed a default admin if admins.dat is missing ──────────
    static void ensureDefaultAdmin();
};
