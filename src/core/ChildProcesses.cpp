#include "managers/CameraManager.h"
#include "managers/LidarManager.h"
#include "managers/ControllerCommsMgr.h"
#include "managers/OWCManager.h" 

#include "hal/CameraDriver_IMX219.h"
#include "hal/LidarDriver.h"
#include "hal/UartSerialLink.h"
#include "hal/IntelDPDKChannel.h"

#include "services/LoggingService.h"
#include "services/ConfigService.h"


#include <thread>
#include <chrono>
#include <atomic>
#include <csignal>

namespace {
    std::atomic<bool> g_lidarStopRequested{false};

    void lidarSignalHandler(int) {
        g_lidarStopRequested.store(true);
    }
    
    std::atomic<bool> g_controllerStopRequested{false};

    void controllerSignalHandler(int) {
        g_controllerStopRequested.store(true);
    }

    std::atomic<bool> g_owcStopRequested{false};

    void owcSignalHandler(int) {
        g_owcStopRequested.store(true);
    }

    
}


namespace childprocs {


    
int cameraDummyMain() {
    LoggingService::instance().info("[cameraProcess] Starting camera process...");

    ConfigService config("config.json");
    if (!config.load()) {
        LoggingService::instance().error("[cameraProcess] Failed to load config.json");
        return 1;
    }

    SharedRingBuffer ring(SharedRingBuffer::kRingName,64*1024*1024,SharedRingBuffer::Role::Open);
    auto cameraDriver = std::make_unique<CameraDriver_IMX219>();
    CameraManager camManager(std::move(cameraDriver), &config, &ring);

    if (!camManager.init()) {
        LoggingService::instance().error("[cameraProcess] CameraManager init failed");
        return 1;
    }

    camManager.runLoop();
    return 0;
}

int lidarDummyMain() {
    LoggingService::instance().info("[lidarProcess] Starting lidar process...");

    // Install signal handlers for clean shutdown in this child
    std::signal(SIGINT,  lidarSignalHandler);
    std::signal(SIGTERM, lidarSignalHandler);

    ConfigService config("config.json");
    if (!config.load()) {
        LoggingService::instance().error("[lidarProcess] Failed to load config.json");
        return 1;
    }

    SharedRingBuffer ring(SharedRingBuffer::kRingName,64*1024*1024,SharedRingBuffer::Role::Open);
    auto lidarDriver = std::make_unique<LidarDriver>();
    LidarManager lidarManager(std::move(lidarDriver), &config, &ring);

    if (!lidarManager.init()) {
        LoggingService::instance().error("[lidarProcess] LidarManager init failed");
        return 1;
    }

    lidarManager.runLoop(g_lidarStopRequested);

    LoggingService::instance().info("[lidarProcess] Exiting cleanly.");
    return 0;
}

int controllerCommsMain() {
    LoggingService::instance().info("[controllerCommsProcess] Starting...");

    std::signal(SIGINT,  controllerSignalHandler);
    std::signal(SIGTERM, controllerSignalHandler);

    ConfigService config("config.json");
    if (!config.load()) {
        LoggingService::instance().error("[controllerCommsProcess] Failed to load config.json");
        return 1;
    }

    SharedRingBuffer ring(SharedRingBuffer::kRingName,64*1024*1024,SharedRingBuffer::Role::Open);
    auto serialLink = std::make_unique<UartSerialLink>();
    ControllerCommsMgr mgr(std::move(serialLink), &config,&ring);

    if (!mgr.init()) {
        LoggingService::instance().error("[controllerCommsProcess] init() failed");
        return 1;
    }

    mgr.runLoop(g_controllerStopRequested);

    LoggingService::instance().info("[controllerCommsProcess] Exiting cleanly.");
    return 0;
}

int OWClinkMain() {
    LoggingService::instance().info("[OWClinkProcess] Starting...");

    std::signal(SIGINT,  owcSignalHandler);
    std::signal(SIGTERM, owcSignalHandler);

    ConfigService config("config.json");
    if (!config.load()) {
        LoggingService::instance().error("[OWClinkProcess] Failed to load config.json");
        return 1;
    }

    int portId = config.getInt("owc.dpdk_port_id");
    
    // 1. Properly initialize the scheduler and channel
    auto scheduler = std::make_unique<RealtimeScheduler>(config);
    auto channel = std::make_unique<IntelDPDKChannel>(portId);
    
    SharedRingBuffer ring(SharedRingBuffer::kRingName, 64*1024*1024, SharedRingBuffer::Role::Open);

    // 2. Initialize OWCManager once
    OWCManager owc(std::move(channel), &ring, scheduler.get(),&config);

    if (!owc.start()) {
        LoggingService::instance().error("[owcProcess] OWCManager start failed");
        return 1;
    }

    LoggingService::instance().info("[owcProcess] OWC System started successfully.");

    // 3. Keep the process alive while background threads (spawned by start()) do the work
    while (!g_owcStopRequested.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100)); // Don't burn CPU here; let DPDK threads work
    }

    LoggingService::instance().info("[owcProcess] Stop requested. Stopping...");
    owc.stop(); // Cleanly joins threads and releases DPDK ports

    LoggingService::instance().info("[owcProcess] Exiting cleanly.");
    return 0;
}

} // namespace childprocs





