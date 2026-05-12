#include "managers/LidarManager.h"
#include "services/LoggingService.h"

#include <thread>
#include <chrono>

LidarManager::LidarManager(std::unique_ptr<ILidar> driver, ConfigService* config, SharedRingBuffer* ring)
    : driver_(std::move(driver)), config_(config), ring_(ring) {}

    
bool LidarManager::loadConfig() {
    if (!config_) {
        LoggingService::instance().error("[LidarManager] ConfigService is null");
        return false;
    }

    port_ = config_->getString("lidar.port");
    if (port_.empty()) {
        port_ = "/dev/ttyUSB0";
    }

    baudrate_ = config_->getInt("lidar.baud");
    if (baudrate_ <= 0) {
        baudrate_ = 115200;
    }

    LoggingService::instance().info(
        "[LidarManager] Config: port=" + port_ +
        ", baud=" + std::to_string(baudrate_)
    );

    return true;
}

bool LidarManager::init() {
    if (!loadConfig()) return false;

    if (!driver_->init(port_, baudrate_)) {
        LoggingService::instance().error("[LidarManager] Failed to init driver");
        return false;
    }

    if (!driver_->start()) {
        LoggingService::instance().error("[LidarManager] Failed to start driver");
        return false;
    }

    return true;
}

void LidarManager::runLoop(std::atomic<bool>& stopFlag) {
    LoggingService::instance().info("[LidarManager] Entering runLoop()");

    // Sequence counter for scans pushed into the ring
    uint64_t seq = 0;

    // Throttled warning if ring is missing
    bool warnedNoRing = false;

    while (!stopFlag.load()) {
        LidarScan scan;
        if (driver_->pollScan(scan)) {

            // Only push if we have a ring buffer
            if (!ring_) {
                if (!warnedNoRing) {
                    LoggingService::instance().warn("[LidarManager] ring_ is null, not pushing scans.");
                    warnedNoRing = true;
                }
                continue;
            }

            // If empty scan, skip
            if (scan.points.empty()) {
                continue;
            }

            // --------- Pack scan into bytes ---------
            // Payload format:
            // [uint32_t pointCount][LidarPoint pointCount times]
            //
            // This assumes LidarPoint is trivially copyable.
            const uint32_t count = static_cast<uint32_t>(scan.points.size());

            const size_t headerSize = sizeof(uint32_t);
            const size_t pointsSize = sizeof(scan.points[0]) * scan.points.size();
            const size_t totalSize  = headerSize + pointsSize;

            std::vector<uint8_t> payload;
            payload.resize(totalSize);

            // write count
            std::memcpy(payload.data(), &count, sizeof(uint32_t));

            // write points raw
            std::memcpy(payload.data() + headerSize,
                        reinterpret_cast<const uint8_t*>(scan.points.data()),
                        pointsSize);

            // --------- Push into ring buffer ---------
            ++seq;

            ring_->push(
                2,                                // type: lidar
                seq,                              // sequence
                0,                                // tsNs (0 => ring uses its own clock)
                payload.data(),                   // payload bytes
                static_cast<uint32_t>(payload.size())
            );
            LoggingService::instance().info(
                "[LidarManager] Pushed scan to ring buffer, seq=" + std::to_string(seq) +
                ", points=" + std::to_string(count)
            );
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    }

    LoggingService::instance().info("[LidarManager] Stop requested, stopping driver...");
    driver_->stop();  // stop scan + motor
}


