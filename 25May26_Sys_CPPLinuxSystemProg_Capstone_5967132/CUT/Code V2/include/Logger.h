#pragma once
#include <string>
#include <fstream>
#include <mutex>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <iostream>

// DCRMS_CL_04 / DCRMS_SR_08 : four verbosity levels
enum class LogLevel { CRITICAL = 0, OPERATIONAL = 1, ADVISORY = 2, TRACE = 3 };

class Logger {
public:
    static Logger& instance() {
        static Logger inst;
        return inst;
    }

    void init(const std::string& filepath, LogLevel maxLevel = LogLevel::TRACE) {
        std::lock_guard<std::mutex> lk(mtx_);
        if (ofs_.is_open()) ofs_.close();
        ofs_.open(filepath, std::ios::app);
        maxLevel_ = maxLevel;
        filepath_  = filepath;
    }

    void setLevel(LogLevel lvl) {
        std::lock_guard<std::mutex> lk(mtx_);
        maxLevel_ = lvl;
    }

    void log(LogLevel lvl, const std::string& component, const std::string& msg) {
        if (lvl > maxLevel_) return;
        std::lock_guard<std::mutex> lk(mtx_);
        std::string line = format(lvl, component, msg);
        if (ofs_.is_open()) ofs_ << line << "\n";
        std::cout << line << "\n";
    }

    // Convenience wrappers
    void critical    (const std::string& c, const std::string& m) { log(LogLevel::CRITICAL,    c, m); }
    void operational (const std::string& c, const std::string& m) { log(LogLevel::OPERATIONAL, c, m); }
    void advisory    (const std::string& c, const std::string& m) { log(LogLevel::ADVISORY,    c, m); }
    void trace       (const std::string& c, const std::string& m) { log(LogLevel::TRACE,       c, m); }

private:
    Logger() = default;
    ~Logger() { if (ofs_.is_open()) ofs_.close(); }
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::string levelStr(LogLevel lvl) {
        switch (lvl) {
            case LogLevel::CRITICAL:    return "CRITICAL   ";
            case LogLevel::OPERATIONAL: return "OPERATIONAL";
            case LogLevel::ADVISORY:    return "ADVISORY   ";
            case LogLevel::TRACE:       return "TRACE      ";
        }
        return "UNKNOWN";
    }

    std::string timestamp() {
        auto now  = std::chrono::system_clock::now();
        auto tt   = std::chrono::system_clock::to_time_t(now);
        auto ms   = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) % 1000;
        std::ostringstream oss;
        oss << std::put_time(std::localtime(&tt), "%Y-%m-%d %H:%M:%S");
        oss << "." << std::setw(3) << std::setfill('0') << ms.count();
        return oss.str();
    }

    std::string format(LogLevel lvl, const std::string& comp, const std::string& msg) {
        return "[" + timestamp() + "] [" + levelStr(lvl) + "] [" + comp + "] " + msg;
    }

    std::ofstream ofs_;
    std::mutex    mtx_;
    LogLevel      maxLevel_ = LogLevel::TRACE;
    std::string   filepath_;
};

#define LOG_CRITICAL(comp, msg)    Logger::instance().critical(comp, msg)
#define LOG_OPERATIONAL(comp, msg) Logger::instance().operational(comp, msg)
#define LOG_ADVISORY(comp, msg)    Logger::instance().advisory(comp, msg)
#define LOG_TRACE(comp, msg)       Logger::instance().trace(comp, msg)