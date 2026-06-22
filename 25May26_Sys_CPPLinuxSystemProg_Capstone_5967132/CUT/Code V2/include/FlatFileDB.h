#pragma once
// ── FlatFileDB ─────────────────────────────────────────────────────────────
// Persistent system registry stored as a pipe-delimited flat file.
// DCRMS_SR_01 : maintains node identities, credentials, redirection params.
// Uses STL: unordered_map (O(1) lookup), vector (iteration/sorting), mutex.

#include "NodeInfo.h"
#include "Logger.h"
#include <unordered_map>
#include <vector>
#include <fstream>
#include <mutex>
#include <algorithm>
#include <stdexcept>
#include <chrono>

class FlatFileDB {
public:
    explicit FlatFileDB(const std::string& path) : dbPath_(path) {
        loadFromDisk();
    }

    // ── CRUD ──────────────────────────────────────────────────────────────
    bool addNode(NodeInfo ni) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (nodes_.count(ni.nodeId)) return false;   // duplicate
        ni.enrolledAt = epochNow();
        nodes_[ni.nodeId] = ni;
        appendLine(ni.serialize());
        LOG_OPERATIONAL("FlatFileDB", "Node enrolled: " + ni.nodeId);
        return true;
    }

    bool updateNode(const NodeInfo& ni) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = nodes_.find(ni.nodeId);
        if (it == nodes_.end()) return false;
        it->second = ni;
        flushAll();
        LOG_ADVISORY("FlatFileDB", "Node updated: " + ni.nodeId);
        return true;
    }

    bool removeNode(const std::string& id) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (!nodes_.erase(id)) return false;
        flushAll();
        LOG_OPERATIONAL("FlatFileDB", "Node removed: " + id);
        return true;
    }

    // Returns nullptr if not found
    const NodeInfo* findNode(const std::string& id) const {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = nodes_.find(id);
        return (it == nodes_.end()) ? nullptr : &it->second;
    }

    NodeInfo* findNodeMutable(const std::string& id) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = nodes_.find(id);
        return (it == nodes_.end()) ? nullptr : &it->second;
    }

    std::vector<NodeInfo> allNodes() const {
        std::lock_guard<std::mutex> lk(mtx_);
        std::vector<NodeInfo> result;
        result.reserve(nodes_.size());
        for (auto& kv : nodes_) result.push_back(kv.second);
        // Sort by nodeId for deterministic output (STL algorithm)
        std::sort(result.begin(), result.end(),
            [](const NodeInfo& a, const NodeInfo& b){ return a.nodeId < b.nodeId; });
        return result;
    }

    std::vector<NodeInfo> activeNodes() const {
        auto all = allNodes();
        std::vector<NodeInfo> active;
        std::copy_if(all.begin(), all.end(), std::back_inserter(active),
            [](const NodeInfo& n){ return n.active; });
        return active;
    }

    bool authenticate(const std::string& id, const std::string& hash) const {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = nodes_.find(id);
        if (it == nodes_.end()) return false;
        return it->second.passwordHash == hash && it->second.active;
    }

    size_t size() const {
        std::lock_guard<std::mutex> lk(mtx_);
        return nodes_.size();
    }

    void purgeAll() {
        std::lock_guard<std::mutex> lk(mtx_);
        nodes_.clear();
        flushAll();
        LOG_CRITICAL("FlatFileDB", "All node entries purged.");
    }

private:
    std::string dbPath_;
    mutable std::mutex mtx_;
    std::unordered_map<std::string, NodeInfo> nodes_;   // STL container

    void loadFromDisk() {
        std::ifstream ifs(dbPath_);
        if (!ifs.is_open()) return;
        std::string line;
        while (std::getline(ifs, line)) {
            if (line.empty() || line[0] == '#') continue;
            NodeInfo ni = NodeInfo::deserialize(line);
            if (!ni.nodeId.empty()) nodes_[ni.nodeId] = ni;
        }
        LOG_OPERATIONAL("FlatFileDB", "Loaded " + std::to_string(nodes_.size())
                        + " nodes from " + dbPath_);
    }

    void appendLine(const std::string& line) {
        std::ofstream ofs(dbPath_, std::ios::app);
        ofs << line << "\n";
    }

    void flushAll() {
        std::ofstream ofs(dbPath_, std::ios::trunc);
        ofs << "# DCRMS Node Registry\n";
        for (auto& kv : nodes_) ofs << kv.second.serialize() << "\n";
    }

    static long long epochNow() {
        return std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    }
};