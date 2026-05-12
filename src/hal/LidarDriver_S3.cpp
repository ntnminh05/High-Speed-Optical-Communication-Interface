#include "hal/LidarDriver.h"
#include "services/LoggingService.h"

// Include your actual Slamtec S3 SDK headers here.
// Adjust the path and names to what you have from Slamtec.
#include "sl_lidar.h"
#include "sl_lidar_driver.h"

using namespace sl;

LidarDriver::LidarDriver() = default;

LidarDriver::~LidarDriver() {
    stop();
    disconnectDriver();
}

bool LidarDriver::init(const std::string& port, int baudrate) {
    port_ = port;
    baudrate_ = baudrate;

    LoggingService::instance().info(
        "[LidarDriver] init(): port=" + port_ +
        ", baud=" + std::to_string(baudrate_)
    );

    return connectDriver();
}

bool LidarDriver::connectDriver() {
    if (connected_) {
        return true;
    }

    // Create driver instance
    driver_ = *createLidarDriver();
    if (!driver_) {
        LoggingService::instance().error("[LidarDriver] Failed to create lidar driver instance");
        return false;
    }

    // Create serial channel
    channel_ = *createSerialPortChannel(port_.c_str(), baudrate_);
    if (!channel_) {
        LoggingService::instance().error("[LidarDriver] Failed to create serial channel");
        return false;
    }

    sl_result res = driver_->connect(channel_);
    if (SL_IS_FAIL(res)) {
        LoggingService::instance().error(
            "[LidarDriver] Failed to connect to lidar on " + port_
        );
        return false;
    }

    LoggingService::instance().info("[LidarDriver] Connected to lidar.");
    connected_ = true;
    return true;
}

void LidarDriver::disconnectDriver() {
    if (driver_) {
        driver_->disconnect();
        delete driver_;
        driver_ = nullptr;
    }

    if (channel_) {
        delete channel_;
        channel_ = nullptr;
    }

    connected_ = false;
    scanning_ = false;

    LoggingService::instance().info("[LidarDriver] Disconnected lidar driver.");
}

bool LidarDriver::start() {
    if (!connected_) {
        LoggingService::instance().error("[LidarDriver] start() called but driver not connected");
        return false;
    }

    // Start motor and scan (values sample-based; adjust according to Slamtec docs)
    sl_result res;

    res = driver_->setMotorSpeed();
    if (SL_IS_FAIL(res)) {
        LoggingService::instance().error("[LidarDriver] setMotorSpeed() failed");
        return false;
    }

    // The arguments for startScan may differ for S3; adjust as in your script.
    res = driver_->startScan(0, 1);
    if (SL_IS_FAIL(res)) {
        LoggingService::instance().error("[LidarDriver] startScan() failed");
        return false;
    }

    scanning_ = true;
    LoggingService::instance().info("[LidarDriver_S3] Lidar scan started.");
    return true;
}

void LidarDriver::stop() {
    if (!driver_) return;

    if (scanning_) {
        driver_->stop();
        scanning_ = false;
        LoggingService::instance().info("[LidarDriver] Lidar scan stopped.");
    }

    sl_result res = driver_->setMotorSpeed(0);
    if (SL_IS_FAIL(res)) {
        LoggingService::instance().warn("[LidarDriver] setMotorSpeed(0) failed");
    } else {
        LoggingService::instance().info("[LidarDriver] Lidar motor stopped.");
    }
}


bool LidarDriver::pollScan(LidarScan& scan) {
  if (!scanning_) {
        LoggingService::instance().warn("[LidarDriver] pollScan() called while not scanning");
        return false;
    }

    // Typical max count; adjust as needed
    static const size_t MAX_NODES = 8192;
    sl_lidar_response_measurement_node_hq_t nodes[MAX_NODES];
    size_t nodeCount = MAX_NODES;

    sl_result res = driver_->grabScanDataHq(nodes, nodeCount);
    if (SL_IS_FAIL(res)) {
        LoggingService::instance().warn("[LidarDriver] grabScanDataHq() failed");
        return false;
    }

    

    scan.points.clear();
    scan.points.reserve(nodeCount);

    for (size_t i = 0; i < nodeCount; ++i) {
        const auto& node = nodes[i];

        // Use the same conversions as in your working script:
        float angle = (node.angle_z_q14 * 90.f) / 16384.f; // degrees
        float dist_mm = node.dist_mm_q2 / 4.0f;            // mm
        float dist_m = dist_mm / 1000.0f;                  // meters
        uint8_t quality = node.quality >>
                          SL_LIDAR_RESP_MEASUREMENT_QUALITY_SHIFT;

        if (dist_m <= 0.0f) continue; // skip invalid points

        scan.points.push_back(LidarPoint{
            angle,
            dist_m,
            quality
        });
    }	

    //LoggingService::instance().info(
    //    "[LidarDriver] Scan received with " +
    //    std::to_string(scan.points.size()) + " valid points."
   // );

    return true;
}

