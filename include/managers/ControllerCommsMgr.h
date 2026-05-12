#pragma once

#include <string>
#include <atomic>
#include <memory>

#include "interfaces/ISerialLink.h"
#include "services/ConfigService.h"
#include "concurrency/SharedRingBuffer.h"
#include "common/FSOProtocol.h"

class ControllerCommsMgr {
public:
    ControllerCommsMgr(std::unique_ptr<ISerialLink> link,
                       ConfigService* config,
                       SharedRingBuffer* ring);

    bool init();
    void runLoop(std::atomic<bool>& stopFlag);

private:
    std::unique_ptr<ISerialLink> link_;
    ConfigService* config_;
    SharedRingBuffer* ring_ = nullptr;

    std::string device_;
    int baudrate_ = 0;
    uint32_t gasSeq_ = 0;

    bool loadConfig();
    void handleIncomingLine(const std::string& line);
    void publishGasReadings(float ppm, float tempC, float humPct);
    bool parseGasLine(const std::string& line, float& ppm, float& temp, float& hum, bool& gotAny);
};

