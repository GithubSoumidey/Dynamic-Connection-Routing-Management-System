// ════════════════════════════════════════════════════════════
//  AuthenticationManager.cpp
// ════════════════════════════════════════════════════════════
#include "../include/AuthenticationManager.h"

// ─────────────────────────────────────────────────────────────
//  Node login — nodeID + password
//  nodes.dat: nodeID  nodeName  password  state  redirectTarget  redirectPolicy
// ─────────────────────────────────────────────────────────────
NodeRecord AuthenticationManager::getNodeByCredentials(
    int nodeID, const std::string &password)
{
    NodeRecord result;  // nodeID == 0 → failure
    if (password.empty()) return result;

    std::ifstream file(NODES_FILE);
    if (!file) return result;

    int id, redir; std::string name, pass, state, policy;
    while (file >> id >> name >> pass >> state >> redir >> policy) {
        if (id == nodeID && pass == password) {
            result.nodeID         = id;
            result.nodeName       = name;
            result.password       = pass;
            result.state          = state;
            result.redirectTarget = redir;
            result.redirectPolicy = policy;
            file.close();
            return result;
        }
    }
    file.close();
    return result;
}

// ─────────────────────────────────────────────────────────────
//  Admin login — username + password
//  admins.dat: username  password
// ─────────────────────────────────────────────────────────────
AdminRecord AuthenticationManager::getAdmin(
    const std::string &username,
    const std::string &password)
{
    AdminRecord result;
    if (username.empty() || password.empty()) return result;

    std::ifstream file(ADMIN_FILE);
    if (!file) return result;

    std::string user, pass;
    while (file >> user >> pass) {
        if (user == username && pass == password) {
            result.username = user;
            result.password = pass;
            result.valid    = true;
            file.close();
            return result;
        }
    }
    file.close();
    return result;
}

// ─────────────────────────────────────────────────────────────
//  Seed default admin if admins.dat is absent
// ─────────────────────────────────────────────────────────────
void AuthenticationManager::ensureDefaultAdmin() {
    std::ifstream check(ADMIN_FILE);
    if (check) { check.close(); return; }
    std::ofstream file(ADMIN_FILE);
    if (file) { file << "admin admin123\n"; file.close(); }
}
