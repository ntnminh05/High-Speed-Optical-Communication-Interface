#pragma once

#include "interfaces/ILidar.h"
#include "services/ConfigService.h"
#include "concurrency/SharedRingBuffer.h"

#include <memory>
#include <string>
#include <atomic>

class LidarManager {
public:
    LidarManager(std::unique_ptr<ILidar> driver,
                    ConfigService* config,
                    SharedRingBuffer* ring
                    );

    bool init();
    void runLoop(std::atomic<bool>& stopFlag);  // <- pass flag here

private:
    std::unique_ptr<ILidar> driver_;
    ConfigService* config_;
    SharedRingBuffer* ring_ = nullptr; 
    uint32_t seq_ = 0; 
    

    std::string port_;
    int baudrate_ = 0;

    bool loadConfig();
};

