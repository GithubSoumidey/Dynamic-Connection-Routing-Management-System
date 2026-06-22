#pragma once
// ── RoutingEngine ────────────────────────────────────────────────────────────
// Design Patterns used:
//   • Strategy  – RedirectionStrategy (each RedirectMode is a concrete strategy)
//   • Observer  – RoutingObserver interface for event notifications
//   • Singleton – single global routing engine instance
//
// DCRMS_SR_04 : three redirection trigger modes
// DCRMS_SR_06 : state-check on every inbound session request

#include "NodeInfo.h"
#include "FlatFileDB.h"
#include "TelemetryLog.h"
#include "Logger.h"
#include <memory>
#include <vector>
#include <functional>
#include <optional>
#include <string>

// ── Observer Interface ────────────────────────────────────────────────────────
class RoutingObserver {
public:
    virtual ~RoutingObserver() = default;
    virtual void onSessionAccepted (const std::string& src, const std::string& dst) = 0;
    virtual void onSessionRedirected(const std::string& src,
                                     const std::string& dst,
                                     const std::string& newDst) = 0;
    virtual void onSessionRejected (const std::string& src, const std::string& dst,
                                    const std::string& reason) = 0;
};

// ── Strategy Interface ────────────────────────────────────────────────────────
class RedirectionStrategy {
public:
    virtual ~RedirectionStrategy() = default;
    // Returns the final destination nodeId (may differ from requested dst)
    // Returns empty string on rejection
    virtual std::string evaluate(const NodeInfo& dst,
                                  FlatFileDB& db,
                                  const std::string& srcId) = 0;
    virtual RedirectMode mode() const = 0;
};

// ── Concrete Strategies ───────────────────────────────────────────────────────

class NoneStrategy : public RedirectionStrategy {
public:
    std::string evaluate(const NodeInfo& dst, FlatFileDB&, const std::string&) override {
        if (dst.status == NodeStatus::UNAVAILABLE) return "";
        return dst.nodeId;
    }
    RedirectMode mode() const override { return RedirectMode::NONE; }
};

class AbsoluteOverrideStrategy : public RedirectionStrategy {
public:
    std::string evaluate(const NodeInfo& dst, FlatFileDB& db,
                         const std::string&) override {
        // Always redirect to the configured target
        const NodeInfo* tgt = db.findNode(dst.redirectTarget);
        if (!tgt || !tgt->active) {
            LOG_ADVISORY("RoutingEngine", "AbsoluteOverride: target " +
                         dst.redirectTarget + " unavailable, rejecting.");
            return "";
        }
        return tgt->nodeId;
    }
    RedirectMode mode() const override { return RedirectMode::ABSOLUTE_OVERRIDE; }
};

class ResponseTimeoutStrategy : public RedirectionStrategy {
public:
    // In simulation: if status is UNAVAILABLE treat as timed-out
    std::string evaluate(const NodeInfo& dst, FlatFileDB& db,
                         const std::string&) override {
        if (dst.status == NodeStatus::UNAVAILABLE) {
            const NodeInfo* tgt = db.findNode(dst.redirectTarget);
            if (!tgt || !tgt->active) return "";
            return tgt->nodeId;
        }
        return dst.nodeId;
    }
    RedirectMode mode() const override { return RedirectMode::RESPONSE_TIMEOUT; }
};

class ResourceOccupiedStrategy : public RedirectionStrategy {
public:
    std::string evaluate(const NodeInfo& dst, FlatFileDB& db,
                         const std::string&) override {
        if (dst.status == NodeStatus::BUSY || dst.status == NodeStatus::UNAVAILABLE) {
            const NodeInfo* tgt = db.findNode(dst.redirectTarget);
            if (!tgt || !tgt->active) return "";
            return tgt->nodeId;
        }
        return dst.nodeId;
    }
    RedirectMode mode() const override { return RedirectMode::RESOURCE_OCCUPIED; }
};

// ── Factory for strategies ────────────────────────────────────────────────────
static inline std::unique_ptr<RedirectionStrategy> makeStrategy(RedirectMode m) {
    switch (m) {
        case RedirectMode::ABSOLUTE_OVERRIDE: return std::make_unique<AbsoluteOverrideStrategy>();
        case RedirectMode::RESPONSE_TIMEOUT:  return std::make_unique<ResponseTimeoutStrategy>();
        case RedirectMode::RESOURCE_OCCUPIED: return std::make_unique<ResourceOccupiedStrategy>();
        default:                              return std::make_unique<NoneStrategy>();
    }
}

// ── RoutingEngine (Singleton) ─────────────────────────────────────────────────
class RoutingEngine {
public:
    static RoutingEngine& instance() {
        static RoutingEngine eng;
        return eng;
    }

    void init(FlatFileDB* db) { db_ = db; }

    // DCRMS_SR_06 – State Check + routing decision
    // Returns the resolved destination nodeId, or "" on rejection
    std::string resolveSession(const std::string& srcId, const std::string& dstId) {
        if (!db_) return "";
        const NodeInfo* dst = db_->findNode(dstId);
        if (!dst || !dst->active) {
            notify_rejected(srcId, dstId, "node not found or de-enrolled");
            TelemetryLog::instance().record(TelemetryEvent::SESSION_REJECTED, srcId, dstId, "not found");
            return "";
        }

        auto strategy = makeStrategy(dst->redirectMode);
        std::string resolved = strategy->evaluate(*dst, *db_, srcId);

        if (resolved.empty()) {
            notify_rejected(srcId, dstId, "no viable target");
            TelemetryLog::instance().record(TelemetryEvent::SESSION_REJECTED, srcId, dstId, "no target");
            return "";
        }

        if (resolved != dstId) {
            LOG_OPERATIONAL("RoutingEngine", "Redirecting " + srcId + " → " +
                            dstId + " → " + resolved);
            notify_redirected(srcId, dstId, resolved);
            TelemetryLog::instance().record(TelemetryEvent::SESSION_REDIRECTED, srcId, dstId, resolved);
        } else {
            notify_accepted(srcId, dstId);
            TelemetryLog::instance().record(TelemetryEvent::SESSION_ACCEPTED, srcId, dstId, "direct");
        }
        return resolved;
    }

    // Observer registration
    void addObserver(RoutingObserver* obs) { observers_.push_back(obs); }
    void removeObserver(RoutingObserver* obs) {
        observers_.erase(std::remove(observers_.begin(), observers_.end(), obs),
                         observers_.end());
    }

private:
    RoutingEngine() = default;
    FlatFileDB* db_ = nullptr;
    std::vector<RoutingObserver*> observers_;

    void notify_accepted(const std::string& s, const std::string& d) {
        for (auto* o : observers_) o->onSessionAccepted(s, d);
    }
    void notify_redirected(const std::string& s, const std::string& d, const std::string& nd) {
        for (auto* o : observers_) o->onSessionRedirected(s, d, nd);
    }
    void notify_rejected(const std::string& s, const std::string& d, const std::string& r) {
        for (auto* o : observers_) o->onSessionRejected(s, d, r);
    }
};