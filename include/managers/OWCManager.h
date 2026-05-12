#pragma once
#include "interfaces/IOWCChannel.h"
#include "common/FSOProtocol.h"
#include "concurrency/RealtimeScheduler.h"
#include "concurrency/SharedRingBuffer.h"
#include "services/LoggingService.h"
#include "services/ConfigService.h"
#include <memory>
#include <vector>
#include <thread>
#include <atomic>

class OWCManager {
public:
    explicit OWCManager(std::unique_ptr<IOWCChannel> channel,SharedRingBuffer* ring,
        RealtimeScheduler* scheduler, ConfigService* config);
    ~OWCManager();

    bool start();
    void stop();

    // The high-level functions the rest of the UAV system uses
    void sendCameraFrame(const std::vector<uint8_t>& frame_data, uint32_t frame_id);
    void sendLidarScan(const std::vector<LidarPoint>& points, uint32_t scan_id);
    void sendGasReading(const GasReadingPayload& gas);
    void rxLoop();
    void txLoop();
private:
    std::unique_ptr<IOWCChannel> channel_;
    SharedRingBuffer* ring_;
    RealtimeScheduler* scheduler_;
    ConfigService* config_;

    std::thread tx_thread_;
    std::thread rx_thread_;
    std::atomic<bool> running_;


    void sendFragmented(FSODataType type, uint32_t frame_id, const uint8_t* data, size_t len);
};