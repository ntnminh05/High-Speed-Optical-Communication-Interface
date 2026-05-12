#pragma once
#include <string>

class IConfigSource {
public:
    virtual ~IConfigSource() = default;

    virtual bool load() = 0;
    virtual std::string getString(const std::string& key) = 0;
    virtual int getInt(const std::string& key) = 0;
    virtual double getDouble(const std::string& key) = 0;
};

