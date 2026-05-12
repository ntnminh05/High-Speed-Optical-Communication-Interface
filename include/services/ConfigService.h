#pragma once

#include "interfaces/IConfigSource.h"
#include "services/LoggingService.h"
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>

class ConfigService : public IConfigSource {
public:
    ConfigService(const std::string& filename);

    bool load() override;
    std::string getString(const std::string& key) override;
    int getInt(const std::string& key) override;
    double getDouble(const std::string& key) override;

   
    const nlohmann::json& rawJson() const { return config_; }

private:
    std::string filename_;
    nlohmann::json config_;
};

