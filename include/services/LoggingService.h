#pragma once

#include "interfaces/ILogger.h"
#include <fstream>
#include <mutex>

class LoggingService : public ILogger {
public:
    static LoggingService& instance();

    void init(const std::string& logFile);

    void info(const std::string& msg) override;
    void warn(const std::string& msg) override;
    void error(const std::string& msg) override;

private:
    LoggingService() = default;

    std::ofstream logFile_;
    std::mutex mutex_;
    bool initialized_ = false;

    void write(const std::string& level, const std::string& msg);
};
	
