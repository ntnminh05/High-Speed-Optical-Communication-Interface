#include "managers/CameraManager.h"
#include "concurrency/ThreadWrapper.h"
#include "services/LoggingService.h"
#include <chrono>
#include <thread>

CameraManager::CameraManager(std::unique_ptr<ICamera> driver, ConfigService* config, SharedRingBuffer* ring)
    : driver_(std::move(driver)), config_(config), ring_(ring){}

bool CameraManager::loadConfig() {
    if (!config_) {
        LoggingService::instance().error("[CameraManager] ConfigService is null");
        return false;
    }

    // --- Resolution ---
    std::string res = config_->getString("camera.resolution");
    if (res.empty()) {
        res = "1920x1080"; // default
    }

    // Parse format like "1920x1080" or "1920X1080"
    int w = 0, h = 0;
    {
        // make a lowercase copy so 'X' also works
        for (auto& c : res) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

        size_t xPos = res.find('x');
        if (xPos == std::string::npos) {
            LoggingService::instance().warn("[CameraManager] Invalid camera.resolution format: " + res + ", using default 1920x1080");
            w = 1920;
            h = 1080;
        } else {
            try {
                w = std::stoi(res.substr(0, xPos));
                h = std::stoi(res.substr(xPos + 1));
            } catch (...) {
                LoggingService::instance().warn("[CameraManager] Failed to parse camera.resolution: " + res + ", using default 1920x1080");
                w = 1920;
                h = 1080;
            }
        }
    }

    if (w <= 0 || h <= 0) {
        LoggingService::instance().warn("[CameraManager] Parsed invalid resolution, using default 1920x1080");
        w = 1920;
        h = 1080;
    }

    width_ = w;
    height_ = h;

 
    int fps = config_->getInt("camera.fps");
    if (fps <= 0) fps = 30;
    fps_ = fps;


    device_ = config_->getString("camera.device");
    if (device_.empty()) {
        device_ = "/dev/video0"; // sane default
    }

    LoggingService::instance().info(
        "[CameraManager] Config: device=" + device_ +
        ", resolution=" + std::to_string(width_) + "x" + std::to_string(height_) +
        ", fps=" + std::to_string(fps_)
    );

    return true;
}

bool CameraManager::init() {
    if (!driver_) {
        LoggingService::instance().error("[CameraManager] Driver is null");
        return false;
    }

    if (!loadConfig()) {
        LoggingService::instance().error("[CameraManager] loadConfig() failed");
        return false;
    }

    if (!driver_->init(device_, width_, height_, fps_)) {
        LoggingService::instance().error("[CameraManager] Driver init() failed");
        return false;
    }

    if (!driver_->start()) {
        LoggingService::instance().error("[CameraManager] Driver start() failed");
        return false;
    }

    LoggingService::instance().info("[CameraManager] init() successful");
    return true;
}

void CameraManager::runLoop() {
    LoggingService::instance().info("[CameraManager] Entering runLoop()");

    const auto framePeriod = std::chrono::milliseconds(1000 / (fps_ > 0 ? fps_ : 30));


    int consecutiveFailures = 0;
    constexpr int kMaxFailures = 50; 

    while (true) {
        CameraFrame frame;

        if (driver_ && driver_->captureFrame(frame)) {
            consecutiveFailures = 0;

            LoggingService::instance().info(
                "[CameraManager] Frame received (" +
                std::to_string(frame.width) + "x" +
                std::to_string(frame.height) + ", " +
                std::to_string(frame.data.size()) + " bytes)"
            );

            if (ring_ && !frame.data.empty()) {

                ++seq_;

                ring_->push(
                    1,                          // type: camera
                    seq_,                       // sequence
                    0,                          // tsNs (0 => ring uses its own clock)
                    frame.data.data(),          // payload
                    static_cast<uint32_t>(frame.data.size())
                );

                LoggingService::instance().info(
                    "[CameraManager] Pushed frame to ring buffer, seq=" + std::to_string(seq_)
                );
            }


        } else {
            ++consecutiveFailures;


            if (consecutiveFailures == 1 || (consecutiveFailures % 10 == 0)) {
                LoggingService::instance().warn(
                    "[CameraManager] captureFrame() failed (" +
                    std::to_string(consecutiveFailures) + " consecutive failures)"
                );
            }

            // If the camera is unplugged / pipeline stopped, exit cleanly after retries
            if (consecutiveFailures >= kMaxFailures) {
                LoggingService::instance().warn(
                    "[CameraManager] Too many capture failures. Exiting runLoop()."
                );
                break;
            }
        }

        std::this_thread::sleep_for(framePeriod);  // Control the frame rate
    }

    LoggingService::instance().info("[CameraManager] Leaving runLoop()");
}

