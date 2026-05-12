#include "services/LoggingService.h"
#include "core/SystemCoordinator.h"

int main() {
    LoggingService::instance().init("jetson_runtime.log");
    LoggingService::instance().info("[Main] UAV Jetson runtime starting...");

    SystemCoordinator coordinator;
    coordinator.run();
    return 0;
}

