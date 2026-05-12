#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

class ISerialLink {
public:
    virtual ~ISerialLink() = default;

    // Open / close
    virtual bool open(const std::string& device, int baudrate) = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;

    // Raw bytes
    virtual bool writeBytes(const std::uint8_t* data, std::size_t len) = 0;
    virtual std::size_t readBytes(std::uint8_t* buffer, std::size_t maxLen) = 0;

    // Convenience helpers
    virtual bool writeString(const std::string& s) = 0;
    virtual bool readLine(std::string& outLine) = 0;
};

