#pragma once
// ── MessageStore ─────────────────────────────────────────────────────────────
// Stores node-to-node messages in a flat file (pipe-delimited).
// Each message line: msgId|fromNode|toNode|timestampUs|status|body
//
// STL containers used:
//   unordered_map<nodeId, deque<NodeMessage>>  – per-node inbox
//   deque  – efficient front-pop (mark-as-read removes from front)

#include "Logger.h"
#include <string>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <deque>
#include <vector>
#include <sstream>
#include <chrono>
#include <algorithm>
#include <atomic>

enum class MsgStatus { UNREAD, READ };

struct NodeMessage {
    std::string msgId;
    std::string fromNode;
    std::string toNode;
    long long   timestampUs = 0;
    MsgStatus   status      = MsgStatus::UNREAD;
    std::string body;          // URL-encoded to avoid pipe/newline issues

    std::string serialize() const {
        return msgId + "|" + fromNode + "|" + toNode + "|"
             + std::to_string(timestampUs) + "|"
             + (status == MsgStatus::READ ? "READ" : "UNREAD") + "|"
             + body;
    }

    static NodeMessage deserialize(const std::string& line) {
        NodeMessage m;
        std::istringstream iss(line);
        std::string tok;
        std::vector<std::string> p;
        // body may contain spaces; split on first 5 pipes only
        int col = 0;
        std::string rest = line;
        for (int i = 0; i < 5; ++i) {
            auto pos = rest.find('|');
            if (pos == std::string::npos) break;
            p.push_back(rest.substr(0, pos));
            rest = rest.substr(pos + 1);
            col++;
        }
        p.push_back(rest);  // body (may contain spaces)
        if (p.size() < 6) return m;
        m.msgId       = p[0];
        m.fromNode    = p[1];
        m.toNode      = p[2];
        m.timestampUs = std::stoll(p[3]);
        m.status      = (p[4] == "READ") ? MsgStatus::READ : MsgStatus::UNREAD;
        m.body        = p[5];
        return m;
    }

    // Encode spaces as %20 for wire transport (simple, not full URL encode)
    static std::string encode(const std::string& s) {
        std::string out;
        for (char c : s) {
            if (c == ' ')  out += "%20";
            else if (c == '|') out += "%7C";
            else if (c == '\n') out += "%0A";
            else out += c;
        }
        return out;
    }

    static std::string decode(const std::string& s) {
        std::string out;
        for (size_t i = 0; i < s.size(); ) {
            if (s[i] == '%' && i + 2 < s.size()) {
                std::string hex = s.substr(i+1, 2);
                if (hex == "20") { out += ' '; i += 3; }
                else if (hex == "7C") { out += '|'; i += 3; }
                else if (hex == "0A") { out += '\n'; i += 3; }
                else { out += s[i++]; }
            } else {
                out += s[i++];
            }
        }
        return out;
    }
};

class MessageStore {
public:
    static MessageStore& instance() {
        static MessageStore inst;
        return inst;
    }

    void init(const std::string& path) {
        std::lock_guard<std::mutex> lk(mtx_);
        path_ = path;
        loadFromDisk();
    }

    // Send a message from one node to another
    NodeMessage send(const std::string& from, const std::string& to,
                     const std::string& body) {
        NodeMessage msg;
        msg.msgId       = genId();
        msg.fromNode    = from;
        msg.toNode      = to;
        msg.timestampUs = microNow();
        msg.status      = MsgStatus::UNREAD;
        msg.body        = NodeMessage::encode(body);

        std::lock_guard<std::mutex> lk(mtx_);
        inbox_[to].push_back(msg);
        appendLine(msg.serialize());
        LOG_OPERATIONAL("MessageStore", "MSG " + msg.msgId +
                        " from=" + from + " to=" + to);
        return msg;
    }

    // Get all messages for a node (unread only or all)
    std::vector<NodeMessage> getInbox(const std::string& nodeId,
                                       bool unreadOnly = false) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = inbox_.find(nodeId);
        if (it == inbox_.end()) return {};
        std::vector<NodeMessage> result;
        for (auto& m : it->second) {
            if (!unreadOnly || m.status == MsgStatus::UNREAD)
                result.push_back(m);
        }
        return result;
    }

    // Get sent messages by a node
    std::vector<NodeMessage> getSent(const std::string& nodeId) {
        std::lock_guard<std::mutex> lk(mtx_);
        std::vector<NodeMessage> result;
        for (auto& kv : inbox_) {
            for (auto& m : kv.second) {
                if (m.fromNode == nodeId) result.push_back(m);
            }
        }
        // Sort by timestamp (STL algorithm)
        std::sort(result.begin(), result.end(),
            [](const NodeMessage& a, const NodeMessage& b){
                return a.timestampUs < b.timestampUs; });
        return result;
    }

    // Mark all messages to a node as read
    void markRead(const std::string& nodeId) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = inbox_.find(nodeId);
        if (it == inbox_.end()) return;
        for (auto& m : it->second) m.status = MsgStatus::READ;
        flushAll();
    }

    // Mark a specific message as read
    void markReadById(const std::string& msgId) {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& kv : inbox_) {
            for (auto& m : kv.second) {
                if (m.msgId == msgId) { m.status = MsgStatus::READ; flushAll(); return; }
            }
        }
    }

    // Delete a message by ID
    bool deleteMsg(const std::string& msgId) {
        std::lock_guard<std::mutex> lk(mtx_);
        for (auto& kv : inbox_) {
            auto& dq = kv.second;
            for (auto it = dq.begin(); it != dq.end(); ++it) {
                if (it->msgId == msgId) { dq.erase(it); flushAll(); return true; }
            }
        }
        return false;
    }

    size_t unreadCount(const std::string& nodeId) {
        std::lock_guard<std::mutex> lk(mtx_);
        auto it = inbox_.find(nodeId);
        if (it == inbox_.end()) return 0;
        return std::count_if(it->second.begin(), it->second.end(),
            [](const NodeMessage& m){ return m.status == MsgStatus::UNREAD; });
    }

private:
    MessageStore() = default;
    ~MessageStore() { if (ofs_.is_open()) ofs_.close(); }

    std::string path_;
    mutable std::mutex mtx_;
    std::unordered_map<std::string, std::deque<NodeMessage>> inbox_; // STL
    std::ofstream ofs_;
    std::atomic<long long> counter_{0};

    void loadFromDisk() {
        std::ifstream ifs(path_);
        if (!ifs.is_open()) return;
        std::string line;
        while (std::getline(ifs, line)) {
            if (line.empty() || line[0] == '#') continue;
            NodeMessage m = NodeMessage::deserialize(line);
            if (!m.msgId.empty()) inbox_[m.toNode].push_back(m);
        }
        LOG_OPERATIONAL("MessageStore", "Loaded messages from " + path_);
    }

    void appendLine(const std::string& line) {
        std::ofstream ofs(path_, std::ios::app);
        ofs << line << "\n";
    }

    void flushAll() {
        std::ofstream ofs(path_, std::ios::trunc);
        ofs << "# DCRMS Message Store\n";
        for (auto& kv : inbox_)
            for (auto& m : kv.second)
                ofs << m.serialize() << "\n";
    }

    static long long microNow() {
        return std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::high_resolution_clock::now().time_since_epoch()).count();
    }

    std::string genId() {
        return "msg_" + std::to_string(microNow()) + "_"
               + std::to_string(++counter_);
    }
};