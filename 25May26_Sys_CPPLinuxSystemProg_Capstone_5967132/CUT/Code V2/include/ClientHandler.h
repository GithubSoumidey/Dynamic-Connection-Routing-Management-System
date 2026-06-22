#pragma once
// ── ClientHandler ────────────────────────────────────────────────────────────
// Processes a single client socket connection.
// Design Pattern: Command Pattern
// Added: SEND, INBOX, INBOX_UNREAD, SENT, MSG_READ, MSG_DELETE commands

#include "Protocol.h"
#include "FlatFileDB.h"
#include "RoutingEngine.h"
#include "TelemetryLog.h"
#include "MessageStore.h"
#include "Logger.h"

#include <sys/socket.h>
#include <unistd.h>
#include <string>
#include <sstream>
#include <functional>
#include <unordered_map>

class ClientHandler {
public:
    ClientHandler(int fd, FlatFileDB* db)
        : fd_(fd), db_(db) {}

    void run() {
        LOG_TRACE("ClientHandler", "Client connected fd=" + std::to_string(fd_));
        sendLine("OK DCRMS/1.0 Ready");

        std::string buf;
        char tmp[512];
        while (true) {
            ssize_t n = recv(fd_, tmp, sizeof(tmp) - 1, 0);
            if (n <= 0) break;
            tmp[n] = '\0';
            buf += tmp;
            size_t pos;
            while ((pos = buf.find('\n')) != std::string::npos) {
                std::string rawLine = buf.substr(0, pos);
                buf.erase(0, pos + 1);
                if (!rawLine.empty() && rawLine.back() == '\r') rawLine.pop_back();
                if (rawLine.empty()) continue;
                if (!dispatch(rawLine)) goto done;
            }
        }
        done:
        close(fd_);
        LOG_TRACE("ClientHandler", "Client disconnected fd=" + std::to_string(fd_));
    }

private:
    int fd_;
    FlatFileDB* db_;

    void sendLine(const std::string& msg) {
        std::string out = msg + "\n";
        send(fd_, out.c_str(), out.size(), 0);
    }

    bool dispatch(const std::string& raw) {
        Message m = Message::parse(raw);
        LOG_TRACE("ClientHandler", "CMD: " + raw);

        if      (m.command == "QUIT")         { sendLine("OK Bye"); return false; }
        else if (m.command == "ENROLL")       { handleEnroll(m); }
        else if (m.command == "DEENROLL")     { handleDeenroll(m); }
        else if (m.command == "SETSTATUS")    { handleSetStatus(m); }
        else if (m.command == "SETREDIR")     { handleSetRedir(m); }
        else if (m.command == "CONNECT")      { handleConnect(m); }
        else if (m.command == "HEARTBEAT")    { handleHeartbeat(m); }
        else if (m.command == "ADMIN_LIST")   { handleAdminList(m); }
        else if (m.command == "ADMIN_PURGE")  { handleAdminPurge(m); }
        else if (m.command == "ADMIN_REMOVE") { handleAdminRemove(m); }
        else if (m.command == "TELEMETRY")    { handleTelemetryQuery(m); }
        // ── Messaging commands ────────────────────────────────────────────
        else if (m.command == "SEND")         { handleSend(m); }
        else if (m.command == "INBOX")        { handleInbox(m, false); }
        else if (m.command == "INBOX_UNREAD") { handleInbox(m, true); }
        else if (m.command == "SENT")         { handleSent(m); }
        else if (m.command == "MSG_READ")     { handleMsgRead(m); }
        else if (m.command == "MSG_DELETE")   { handleMsgDelete(m); }
        else if (m.command == "MSG_COUNT")    { handleMsgCount(m); }
        else { sendLine("ERR UNKNOWN_CMD " + m.command); }

        return true;
    }

    // ── Enrollment ────────────────────────────────────────────────────────
    void handleEnroll(const Message& m) {
        if (m.args.size() < 4) {
            sendLine("ERR MISSING_ARGS ENROLL requires nodeId host port password");
            return;
        }
        NodeInfo ni;
        ni.nodeId       = m.arg(0);
        ni.host         = m.arg(1);
        ni.port         = std::stoi(m.arg(2));
        ni.passwordHash = simpleHash(m.arg(3));
        ni.status       = NodeStatus::AVAILABLE;
        ni.active       = true;
        if (db_->addNode(ni)) {
            TelemetryLog::instance().record(TelemetryEvent::NODE_ENROLLED, ni.nodeId);
            sendLine("OK ENROLLED " + ni.nodeId);
        } else {
            sendLine("ERR DUPLICATE Node already enrolled: " + ni.nodeId);
        }
    }

    void handleDeenroll(const Message& m) {
        if (m.args.size() < 2) { sendLine("ERR MISSING_ARGS"); return; }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        NodeInfo* ni = db_->findNodeMutable(m.arg(0));
        if (!ni) { sendLine("ERR NOT_FOUND"); return; }
        ni->active = false;
        db_->updateNode(*ni);
        TelemetryLog::instance().record(TelemetryEvent::NODE_DEENROLLED, m.arg(0));
        sendLine("OK DEENROLLED " + m.arg(0));
    }

    void handleSetStatus(const Message& m) {
        if (m.args.size() < 3) { sendLine("ERR MISSING_ARGS"); return; }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        NodeInfo* ni = db_->findNodeMutable(m.arg(0));
        if (!ni) { sendLine("ERR NOT_FOUND"); return; }
        ni->status = strToNodeStatus(m.arg(2));
        db_->updateNode(*ni);
        TelemetryLog::instance().record(TelemetryEvent::REDIRECT_RULE_CHANGED,
                                        m.arg(0), "", "status=" + m.arg(2));
        sendLine("OK STATUS_UPDATED " + m.arg(0) + " " + m.arg(2));
    }

    void handleSetRedir(const Message& m) {
        if (m.args.size() < 5) { sendLine("ERR MISSING_ARGS"); return; }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        NodeInfo* ni = db_->findNodeMutable(m.arg(0));
        if (!ni) { sendLine("ERR NOT_FOUND"); return; }
        ni->redirectMode   = strToRedirectMode(m.arg(2));
        ni->redirectTarget = m.arg(3);
        ni->timeoutMs      = std::stoi(m.arg(4));
        db_->updateNode(*ni);
        TelemetryLog::instance().record(TelemetryEvent::REDIRECT_RULE_CHANGED,
            m.arg(0), m.arg(3), "mode=" + m.arg(2));
        sendLine("OK REDIR_UPDATED " + m.arg(0));
    }

    void handleConnect(const Message& m) {
        if (m.args.size() < 2) { sendLine("ERR MISSING_ARGS"); return; }
        std::string src = m.arg(0), dst = m.arg(1);
        TelemetryLog::instance().record(TelemetryEvent::SESSION_REQUEST, src, dst);
        std::string resolved = RoutingEngine::instance().resolveSession(src, dst);
        if (resolved.empty()) {
            sendLine("ERR REJECTED No viable destination");
        } else if (resolved != dst) {
            const NodeInfo* tgt = db_->findNode(resolved);
            std::string host = tgt ? tgt->host : "unknown";
            int port         = tgt ? tgt->port : 0;
            sendLine("REDIRECT " + resolved + " " + host + " " + std::to_string(port));
        } else {
            const NodeInfo* tgt = db_->findNode(resolved);
            std::string host = tgt ? tgt->host : "unknown";
            int port         = tgt ? tgt->port : 0;
            sendLine("ACCEPT " + resolved + " " + host + " " + std::to_string(port));
        }
    }

    void handleHeartbeat(const Message& m) {
        TelemetryLog::instance().record(TelemetryEvent::HEARTBEAT, m.arg(0));
        sendLine("OK HB_ACK");
    }

    void handleAdminList(const Message&) {
        auto nodes = db_->allNodes();
        sendLine("OK LIST_START " + std::to_string(nodes.size()));
        for (auto& n : nodes) sendLine("NODEINFO " + n.serialize());
        sendLine("OK LIST_END");
    }

    void handleAdminRemove(const Message& m) {
        if (m.args.empty()) { sendLine("ERR MISSING_ARGS"); return; }
        if (db_->removeNode(m.arg(0))) {
            TelemetryLog::instance().record(TelemetryEvent::ADMIN_ACTION,
                                            "", m.arg(0), "REMOVE");
            sendLine("OK REMOVED " + m.arg(0));
        } else {
            sendLine("ERR NOT_FOUND " + m.arg(0));
        }
    }

    void handleAdminPurge(const Message&) {
        db_->purgeAll();
        TelemetryLog::instance().record(TelemetryEvent::ADMIN_ACTION, "", "", "PURGE_ALL");
        sendLine("OK PURGED");
    }

    void handleTelemetryQuery(const Message& m) {
        size_t n = m.args.empty() ? 20 : (size_t)std::stoul(m.arg(0));
        auto recs = TelemetryLog::instance().recent(n);
        sendLine("OK TEL_START " + std::to_string(recs.size()));
        for (auto& r : recs) sendLine("TELEMETRY " + r.serialize());
        sendLine("OK TEL_END");
    }

    // ── SEND <fromNode> <password> <toNode> <message text...> ─────────────
    // Example: SEND nodeA secretA nodeB Hello%20World
    void handleSend(const Message& m) {
        if (m.args.size() < 4) {
            sendLine("ERR MISSING_ARGS SEND <fromNode> <password> <toNode> <message>");
            return;
        }
        std::string from = m.arg(0);
        std::string pass = m.arg(1);
        std::string to   = m.arg(2);

        // Auth check
        if (!db_->authenticate(from, simpleHash(pass))) {
            sendLine("ERR AUTH_FAIL Invalid credentials for " + from);
            return;
        }

        // Check destination exists
        const NodeInfo* dst = db_->findNode(to);
        if (!dst || !dst->active) {
            sendLine("ERR DEST_NOT_FOUND Node not enrolled: " + to);
            return;
        }

        // Collect remaining args as message body (joined with spaces)
        std::string body;
        for (size_t i = 3; i < m.args.size(); ++i) {
            if (i > 3) body += " ";
            body += m.args[i];
        }

        // Check routing — respect redirection rules
        std::string resolved = RoutingEngine::instance().resolveSession(from, to);
        std::string deliveredTo = resolved.empty() ? to : resolved;

        NodeMessage msg = MessageStore::instance().send(from, deliveredTo, body);

        std::string info = "MSG_ID=" + msg.msgId;
        if (!resolved.empty() && resolved != to) {
            info += " REDIRECTED_TO=" + resolved;
        }
        LOG_OPERATIONAL("ClientHandler", "Message sent: " + from + " -> " + to
                        + " (delivered to " + deliveredTo + ") id=" + msg.msgId);
        sendLine("OK SENT " + info);
    }

    // ── INBOX <nodeId> <password> ─────────────────────────────────────────
    void handleInbox(const Message& m, bool unreadOnly) {
        if (m.args.size() < 2) {
            sendLine("ERR MISSING_ARGS INBOX <nodeId> <password>");
            return;
        }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        auto msgs = MessageStore::instance().getInbox(m.arg(0), unreadOnly);
        sendLine("OK INBOX_START " + std::to_string(msgs.size()));
        for (auto& msg : msgs) {
            // Format: MSG <msgId> FROM=<from> STATUS=<status> BODY=<decoded body>
            std::string status = (msg.status == MsgStatus::UNREAD) ? "UNREAD" : "READ";
            sendLine("MSG " + msg.msgId
                   + " FROM=" + msg.fromNode
                   + " STATUS=" + status
                   + " TIME=" + std::to_string(msg.timestampUs)
                   + " BODY=" + NodeMessage::decode(msg.body));
        }
        sendLine("OK INBOX_END");
        // Auto-mark as read
        MessageStore::instance().markRead(m.arg(0));
    }

    // ── SENT <nodeId> <password> ──────────────────────────────────────────
    void handleSent(const Message& m) {
        if (m.args.size() < 2) {
            sendLine("ERR MISSING_ARGS SENT <nodeId> <password>");
            return;
        }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        auto msgs = MessageStore::instance().getSent(m.arg(0));
        sendLine("OK SENT_START " + std::to_string(msgs.size()));
        for (auto& msg : msgs) {
            sendLine("MSG " + msg.msgId
                   + " TO=" + msg.toNode
                   + " TIME=" + std::to_string(msg.timestampUs)
                   + " BODY=" + NodeMessage::decode(msg.body));
        }
        sendLine("OK SENT_END");
    }

    // ── MSG_READ <nodeId> <password> <msgId> ─────────────────────────────
    void handleMsgRead(const Message& m) {
        if (m.args.size() < 3) { sendLine("ERR MISSING_ARGS"); return; }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        MessageStore::instance().markReadById(m.arg(2));
        sendLine("OK MSG_MARKED_READ " + m.arg(2));
    }

    // ── MSG_DELETE <nodeId> <password> <msgId> ───────────────────────────
    void handleMsgDelete(const Message& m) {
        if (m.args.size() < 3) { sendLine("ERR MISSING_ARGS"); return; }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        if (MessageStore::instance().deleteMsg(m.arg(2))) {
            sendLine("OK MSG_DELETED " + m.arg(2));
        } else {
            sendLine("ERR MSG_NOT_FOUND " + m.arg(2));
        }
    }

    // ── MSG_COUNT <nodeId> <password> ────────────────────────────────────
    void handleMsgCount(const Message& m) {
        if (m.args.size() < 2) { sendLine("ERR MISSING_ARGS"); return; }
        if (!db_->authenticate(m.arg(0), simpleHash(m.arg(1)))) {
            sendLine("ERR AUTH_FAIL"); return;
        }
        size_t unread = MessageStore::instance().unreadCount(m.arg(0));
        size_t total  = MessageStore::instance().getInbox(m.arg(0), false).size();
        sendLine("OK MSG_COUNT TOTAL=" + std::to_string(total)
                 + " UNREAD=" + std::to_string(unread));
    }
};