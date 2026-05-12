#pragma once

#include <vector>
#include <cstdint>
#include <string> 

struct LidarPoint {
    float angle_deg;   // angle in degrees
    float distance_m;  // distance in meters
    uint8_t quality;
};

struct LidarScan {
    std::vector<LidarPoint> points;
};

class ILidar {
public:
    virtual ~ILidar() = default;

    virtual bool init(const std::string& port, int baudrate) = 0;
    virtual bool start() = 0;
    virtual void stop() = 0;

    // Polls one scan; returns true if data was successfully read.
    virtual bool pollScan(LidarScan& scan) = 0;
};

