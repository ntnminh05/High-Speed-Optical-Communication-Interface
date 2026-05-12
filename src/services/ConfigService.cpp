#include "services/ConfigService.h"
#include <fstream>
#include <iostream>

ConfigService::ConfigService(const std::string& filename)
    : filename_(filename) {}

bool ConfigService::load() {
    std::ifstream f(filename_);
    if (!f.is_open()) {
        std::cerr << "Failed to open config: " << filename_ << std::endl;
        LoggingService::instance().error(
            "[ConfigService] Failed to open config: " + filename_);
        return false;
    }

    f >> config_;
    LoggingService::instance().info(
        "[ConfigService] Loaded config from " + filename_);
    return true;
}


std::string ConfigService::getString(const std::string& key) {
    return config_.value(key, "");
}

int ConfigService::getInt(const std::string& key) {
    return config_.value(key, 0);
}

double ConfigService::getDouble(const std::string& key) {
    return config_.value(key, 0.0);
}

