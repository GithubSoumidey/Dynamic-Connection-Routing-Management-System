#pragma once
#include "Common.h"
#include "DataManager.h"

// ─────────────────────────────────────────────
//  SessionManager.h
//  Logs connection sessions — DCRMS_SR_08
// ─────────────────────────────────────────────

class SessionManager {
public:
    void createSession(int source, int target,
                       const std::string &status);
private:
    DataManager sessionData;
};
