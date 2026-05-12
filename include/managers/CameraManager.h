#pragma once

#include "interfaces/ICamera.h"
#include "services/ConfigService.h"
#include <memory>
#include <string>
#include "concurrency/ThreadWrapper.h"
#include "concurrency/SharedRingBuffer.h"
#include "services/ConfigService.h"
#include <memory>

class CameraManager {
public:
    CameraManager(std::unique_ptr<ICamera> driver, ConfigService* config,SharedRingBuffer* ring);

    bool loadConfig();
    bool init();
    void runLoop();

private:
    std::string device_;
    int width_ = 0;
    int height_ = 0;
    int fps_ = 0;
    std::unique_ptr<ICamera> driver_;
    ConfigService* config_;
    SharedRingBuffer* ring_ = nullptr; 
    uint32_t seq_ = 0;
};
