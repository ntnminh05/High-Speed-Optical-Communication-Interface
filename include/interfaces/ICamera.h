#pragma once

#include <vector>
#include <cstdint>
#include <string>

struct CameraFrame {
    std::vector<uint8_t> data; // raw or encoded bytes
    int width = 0;
    int height = 0;
    int channels = 0;          // e.g. 3 for RGB, 1 for grayscale
};

class ICamera {
public:
    virtual ~ICamera() = default;

    virtual bool init(const std::string& device,
                      int width,
                      int height,
                      int fps) = 0;

    virtual bool start() = 0;
    virtual void stop() = 0;

    bool started_ = false;

    // Returns true if a frame was captured, fills 'frame'
    virtual bool captureFrame(CameraFrame& frame) = 0;
};

