// ════════════════════════════════════════════════════════════
//  DataManager.cpp — DCRMS_SR_01
//  nodes.dat: nodeID  nodeName  password  state  redirectTarget  redirectPolicy  timeoutSeconds
// ════════════════════════════════════════════════════════════
#include "../include/DataManager.h"

// ── Parse one record from nodes.dat ───────────────────────────
static bool parseLine(std::istream &in,
                      int &id, std::string &name, std::string &pass,
                      std::string &state, int &redir,
                      std::string &policy, int &timeoutSecs)
{
    if (!(in >> id >> name >> pass >> state >> redir >> policy)) return false;
    // timeoutSeconds is optional for backward compat with old files
    if (!(in >> timeoutSecs)) timeoutSecs = DEFAULT_TIMEOUT_SECS;
    return true;
}

// ─────────────────────────────────────────────────────────────
//  saveNode — append only if nodeID not already present
// ─────────────────────────────────────────────────────────────
void DataManager::saveNode(const NodeRecord &node) {
    std::ifstream check(NODES_FILE);
    if (check) {
        int id, redir, tSecs; std::string name, pass, state, policy;
        while (parseLine(check, id, name, pass, state, redir, policy, tSecs))
            if (id == node.nodeID) { check.close(); return; }
        check.close();
    }
    std::ofstream file(NODES_FILE, std::ios::app);
    if (!file) { UI::err("Cannot open nodes.dat for writing."); return; }
    file << node.nodeID         << " "
         << node.nodeName       << " "
         << node.password       << " "
         << node.state          << " "
         << node.redirectTarget << " "
         << node.redirectPolicy << " "
         << node.timeoutSeconds << "\n";
    file.close();
}

// ─────────────────────────────────────────────────────────────
//  updateNode — rewrite the matching line in place
// ─────────────────────────────────────────────────────────────
void DataManager::updateNode(const NodeRecord &node) {
    std::ifstream file(NODES_FILE);
    std::ofstream temp(TEMP_FILE);
    if (!file || !temp) { UI::err("Cannot open files for updateNode."); return; }

    int id, redir, tSecs; std::string name, pass, state, policy;
    while (parseLine(file, id, name, pass, state, redir, policy, tSecs)) {
        if (id == node.nodeID) {
            temp << node.nodeID         << " "
                 << node.nodeName       << " "
                 << node.password       << " "
                 << node.state          << " "
                 << node.redirectTarget << " "
                 << node.redirectPolicy << " "
                 << node.timeoutSeconds << "\n";
        } else {
            temp << id << " " << name << " " << pass << " "
                 << state << " " << redir << " " << policy << " "
                 << tSecs << "\n";
        }
    }
    file.close(); temp.close();
    remove(NODES_FILE.c_str());
    rename(TEMP_FILE.c_str(), NODES_FILE.c_str());
}

// ─────────────────────────────────────────────────────────────
//  removeNode — delete the matching line
// ─────────────────────────────────────────────────────────────
bool DataManager::removeNode(int nodeID) {
    std::ifstream file(NODES_FILE);
    std::ofstream temp(TEMP_FILE);
    if (!file || !temp) { UI::err("Cannot open files for removeNode."); return false; }

    bool found = false;
    int id, redir, tSecs; std::string name, pass, state, policy;
    while (parseLine(file, id, name, pass, state, redir, policy, tSecs)) {
        if (id == nodeID) { found = true; }
        else {
            temp << id << " " << name << " " << pass << " "
                 << state << " " << redir << " " << policy << " "
                 << tSecs << "\n";
        }
    }
    file.close(); temp.close();
    remove(NODES_FILE.c_str());
    rename(TEMP_FILE.c_str(), NODES_FILE.c_str());
    return found;
}

// ─────────────────────────────────────────────────────────────
//  getNode — look up a single node by ID
// ─────────────────────────────────────────────────────────────
bool DataManager::getNode(int nodeID, NodeRecord &out) {
    std::ifstream file(NODES_FILE);
    if (!file) return false;
    int id, redir, tSecs; std::string name, pass, state, policy;
    while (parseLine(file, id, name, pass, state, redir, policy, tSecs)) {
        if (id == nodeID) {
            out.nodeID         = id;
            out.nodeName       = name;
            out.password       = pass;
            out.state          = state;
            out.redirectTarget = redir;
            out.redirectPolicy = policy;
            out.timeoutSeconds = tSecs;
            file.close();
            return true;
        }
    }
    file.close();
    return false;
}

// ─────────────────────────────────────────────────────────────
//  showNodes — pretty-print all registered nodes
// ─────────────────────────────────────────────────────────────
void DataManager::showNodes() {
    std::ifstream file(NODES_FILE);
    if (!file) { UI::info("No registered nodes found."); return; }

    UI::header("REGISTERED NODES");

    int id, redir, tSecs, idx = 0; std::string name, pass, state, policy;
    bool any = false;
    while (parseLine(file, id, name, pass, state, redir, policy, tSecs)) {
        any = true; idx++;
        bool blocked = isBlocked(id);
        std::cout << "\n  [" << idx << "]  Node ID        : " << id << "\n";
        std::cout <<   "        Node Name      : " << name  << "\n";
        std::cout <<   "        State          : " << state
                  << (blocked ? "  \033[31m[BLOCKED]\033[0m" : "") << "\n";
        std::cout <<   "        Redirect Node  : "
                  << (redir == 0 ? "None" : std::to_string(redir)) << "\n";
        std::cout <<   "        Redirect Policy: " << policy << "\n";
        if (policy == POLICY_TIMEOUT)
            std::cout << "        Timeout (secs) : " << tSecs << "\n";
        UI::divider('-');
    }
    if (!any) UI::info("No registered nodes found.");
    file.close();
}

// ─────────────────────────────────────────────────────────────
//  saveSession
// ─────────────────────────────────────────────────────────────
void DataManager::saveSession(int source, int target,
                               const std::string &status) {
    std::ofstream file(SESSION_FILE, std::ios::app);
    if (file) {
        file << source << " -> " << target << "  [" << status << "]\n";
        file.close();
    }
}

// ─────────────────────────────────────────────────────────────
//  savePolicy — append a routing policy entry to log
// ─────────────────────────────────────────────────────────────
void DataManager::savePolicy(int nodeID, int redirectTarget,
                              const std::string &policy) {
    std::ofstream file(ROUTING_FILE, std::ios::app);
    if (file) {
        file << "Node " << nodeID
             << "  redirect->" << redirectTarget
             << "  policy:" << policy << "\n";
        file.close();
    }
}

// ─────────────────────────────────────────────────────────────
//  Block helpers — blocked.dat stores one nodeID per line
// ─────────────────────────────────────────────────────────────
void DataManager::blockNode(int nodeID) {
    if (isBlocked(nodeID)) return;
    std::ofstream file(BLOCK_FILE, std::ios::app);
    if (file) { file << nodeID << "\n"; file.close(); }
}

void DataManager::unblockNode(int nodeID) {
    std::ifstream file(BLOCK_FILE);
    std::ofstream temp(TEMP_FILE);
    if (!file) return;
    int id;
    while (file >> id)
        if (id != nodeID) temp << id << "\n";
    file.close(); temp.close();
    remove(BLOCK_FILE.c_str());
    rename(TEMP_FILE.c_str(), BLOCK_FILE.c_str());
}

bool DataManager::isBlocked(int nodeID) {
    std::ifstream file(BLOCK_FILE);
    if (!file) return false;
    int id;
    while (file >> id)
        if (id == nodeID) { file.close(); return true; }
    file.close();
    return false;
}

void DataManager::showBlocked() {
    UI::header("BLOCKED NODES");
    std::ifstream file(BLOCK_FILE);
    if (!file) { UI::info("No blocked nodes."); return; }
    int id, count = 0;
    while (file >> id) {
        count++;
        NodeRecord nr;
        std::string label = getNode(id, nr) ? nr.nodeName : "Unknown";
        std::cout << "  [" << count << "]  Node " << id
                  << "  (" << label << ")\n";
    }
    file.close();
    if (count == 0) UI::info("No blocked nodes.");
}
