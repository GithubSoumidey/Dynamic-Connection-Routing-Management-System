// ════════════════════════════════════════════════════════════
//  Logger.cpp — DCRMS_CL_04 / DCRMS_SR_08
//  High-precision millisecond timestamps per SR_08.
// ════════════════════════════════════════════════════════════
#include "../include/Logger.h"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>

LogLevel Logger::verbosity_ = LOG_TRACE;

void Logger::setVerbosity(LogLevel level) { verbosity_ = level; }

// SR_08: high-precision timestamp (YYYY-MM-DD HH:MM:SS.mmm)
static std::string timestamp() {
    using namespace std::chrono;
    auto now      = system_clock::now();
    auto ms       = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    std::time_t t = system_clock::to_time_t(now);
    std::tm     tm{};
    localtime_r(&t, &tm);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S")
        << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return oss.str();
}

std::string Logger::levelTag(LogLevel level) {
    switch (level) {
        case LOG_CRITICAL:    return "CRITICAL   ";
        case LOG_OPERATIONAL: return "OPERATIONAL";
        case LOG_ADVISORY:    return "ADVISORY   ";
        case LOG_TRACE:       return "TRACE      ";
    }
    return "UNKNOWN    ";
}

void Logger::log(LogLevel level, const std::string &message) {
    if (level > verbosity_) return;

    std::string entry =
        "[" + timestamp() + "] [" + levelTag(level) + "] " + message;

    std::ofstream file(TELEMETRY_FILE, std::ios::app);
    if (file) { file << entry << "\n"; file.close(); }

    if (level <= LOG_OPERATIONAL) {
        std::cout << "  " << entry << "\n";
    }
}
