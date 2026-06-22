#pragma once
// ── TelemetryLog ────────────────────────────────────────────────────────────
// DCRMS_SR_08 : High-precision telemetry log for session requests,
//               redirection events and system heartbeats.
// Flat-file: each line is a TSV record.

#include <string>
#include <fstream>
#include <mutex>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <vector>
#include <algorithm>

enum class TelemetryEvent {
    SESSION_REQUEST,
    SESSION_REDIRECTED,
    SESSION_ACCEPTED,
    SESSION_REJECTED,
    NODE_ENROLLED,
    NODE_DEENROLLED,
    REDIRECT_RULE_CHANGED,
    HEARTBEAT,
    ADMIN_ACTION
};

static inline std::string telEventStr(TelemetryEvent e) {
    switch (e) {
        case TelemetryEvent::SESSION_REQUEST:       return "SESSION_REQUEST";
        case TelemetryEvent::SESSION_REDIRECTED:    return "SESSION_REDIRECTED";
        case TelemetryEvent::SESSION_ACCEPTED:      return "SESSION_ACCEPTED";
        case TelemetryEvent::SESSION_REJECTED:      return "SESSION_REJECTED";
        case TelemetryEvent::NODE_ENROLLED:         return "NODE_ENROLLED";
        case TelemetryEvent::NODE_DEENROLLED:       return "NODE_DEENROLLED";
        case TelemetryEvent::REDIRECT_RULE_CHANGED: return "REDIRECT_RULE_CHANGED";
        case TelemetryEvent::HEARTBEAT:             return "HEARTBEAT";
        case TelemetryEvent::ADMIN_ACTION:          return "ADMIN_ACTION";
    }
    return "UNKNOWN";
}

struct TelemetryRecord {
    long long   timestampUs = 0;  // microseconds since epoch
    TelemetryEvent event;
    std::string sourceNode;
    std::string targetNode;
    std::string detail;

    std::string serialize() const {
        std::ostringstream oss;
        oss << timestampUs << "\t"
            << telEventStr(event) << "\t"
            << sourceNode << "\t"
            << targetNode << "\t"
            << detail;
        return oss.str();
    }
};

class TelemetryLog {
public:
    static TelemetryLog& instance() {
        static TelemetryLog inst;
        return inst;
    }

    void init(const std::string& path) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (ofs_.is_open()) ofs_.close();
        ofs_.open(path, std::ios::app);
        path_ = path;
    }

    void record(TelemetryEvent ev,
                const std::string& src  = "",
                const std::string& tgt  = "",
                const std::string& detail = "") {
        TelemetryRecord rec;
        rec.timestampUs = microNow();
        rec.event       = ev;
        rec.sourceNode  = src;
        rec.targetNode  = tgt;
        rec.detail      = detail;

        std::lock_guard<std::mutex> lk(mtx_);
        if (ofs_.is_open()) ofs_ << rec.serialize() << "\n";
        // Also keep in-memory ring buffer (last 1000)
        buffer_.push_back(rec);
        if (buffer_.size() > 1000) buffer_.erase(buffer_.begin());
    }

    // Return last N records
    std::vector<TelemetryRecord> recent(size_t n = 50) const {
        std::lock_guard<std::mutex> lk(mtx_);
        size_t start = buffer_.size() > n ? buffer_.size() - n : 0;
        return std::vector<TelemetryRecord>(buffer_.begin() + start, buffer_.end());
    }

private:
    TelemetryLog() = default;
    ~TelemetryLog() { if (ofs_.is_open()) ofs_.close(); }

    static long long microNow() {
        return std::chrono::duration_cast<std::chrono::microseconds>(
            std::chrono::high_resolution_clock::now().time_since_epoch()).count();
    }

    mutable std::mutex mtx_;
    std::ofstream ofs_;
    std::string   path_;
    std::vector<TelemetryRecord> buffer_;   // STL vector ring
};