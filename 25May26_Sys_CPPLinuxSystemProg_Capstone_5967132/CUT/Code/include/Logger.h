#pragma once
#include "Common.h"

// ─────────────────────────────────────────────
//  Logger.h
//  Four verbosity levels per DCRMS_CL_04
// ─────────────────────────────────────────────

enum LogLevel {
    LOG_CRITICAL    = 0,   // System-breaking errors
    LOG_OPERATIONAL = 1,   // Normal operational events
    LOG_ADVISORY    = 2,   // Warnings / soft anomalies
    LOG_TRACE       = 3    // Fine-grained debug trace
};

class Logger {
public:
    // Minimum level to actually write / print
    static void setVerbosity(LogLevel level);
    static void log(LogLevel level, const std::string &message);

private:
    static LogLevel verbosity_;
    static std::string levelTag(LogLevel level);
};
