#include "services/LoggingService.h"
#include <iostream>
#include <chrono>
#include <iomanip>

LoggingService& LoggingService::instance() {
    static LoggingService service;
    return service;
}

void LoggingService::init(const std::string& logFile) {
    std::lock_guard<std::mutex> lock(mutex_);
    logFile_.open(logFile, std::ios::app);
    initialized_ = true;
}

void LoggingService::write(const std::string& level, const std::string& msg) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);

    std::stringstream ss;
    ss << "[" << std::put_time(std::localtime(&time), "%F %T") << "] "
       << "[" << level << "] " << msg;

    std::string out = ss.str();

    // Console output
    std::cout << out << std::endl;

    // Log file output
    if (initialized_ && logFile_.is_open())
        logFile_ << out << std::endl;
}

void LoggingService::info(const std::string& msg)  { write("INFO", msg); }
void LoggingService::warn(const std::string& msg)  { write("WARN", msg); }
void LoggingService::error(const std::string& msg) { write("ERROR", msg); }

