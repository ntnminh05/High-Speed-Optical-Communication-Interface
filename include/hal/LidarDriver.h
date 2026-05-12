#pragma once

#include "interfaces/ILidar.h"
#include <string>

// Forward declarations from Slamtec SDK namespace sl
namespace sl {
    class ILidarDriver;
    class IChannel;
}

class LidarDriver : public ILidar {
public:
    LidarDriver();
    ~LidarDriver() override;

    bool init(const std::string& port, int baudrate) override;
    bool start() override;
    void stop() override;

    bool pollScan(LidarScan& scan) override;

private:
    std::string port_;
    int baudrate_ = 0;

    sl::ILidarDriver* driver_ = nullptr;
    sl::IChannel* channel_ = nullptr;
    bool connected_ = false;
    bool scanning_ = false;

    bool connectDriver();
    void disconnectDriver();
};

