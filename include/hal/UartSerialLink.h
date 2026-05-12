#pragma once

#include "interfaces/ISerialLink.h"
#include <string>

class UartSerialLink : public ISerialLink {
public:
    UartSerialLink();
    ~UartSerialLink() override;

    bool open(const std::string& device, int baudrate) override;
    void close() override;
    bool isOpen() const override;

    bool writeBytes(const std::uint8_t* data, std::size_t len) override;
    std::size_t readBytes(std::uint8_t* buffer, std::size_t maxLen) override;

    bool writeString(const std::string& s) override;
    bool readLine(std::string& outLine) override;

private:
    int fd_;
    std::string readBuffer_;

    bool configurePort(int fd, int baudrate);
};

