#pragma once

#include "concurrency/ProcessLauncher.h"     // For launching child processes
#include "services/ConfigService.h"          // For configuration management
#include "concurrency/SharedRingBuffer.h"        // (Optional) shared memory abstraction
#include "concurrency/IPCChannel.h"          // IPC server in parent
#include "concurrency/RealtimeScheduler.h"   // For process scheduling and priorities

#include <memory>

class SystemCoordinator {
public:
    SystemCoordinator();
    
    // Start the system by launching processes and supervising them
    void run();

private:
    void startChildren();    // Start child processes
    void supervisionLoop();  // Monitor system health and manage communication
    void shutdownChildren(); // Shutdown child processes gracefully

private:
    std::unique_ptr<SharedRingBuffer> sharedRing_; // Move it here
    ProcessLauncher processLauncher_;                 // Launch + track forked children
    bool stopRequested_;                              // (Kept if you want it; not required if using global atomic)
    std::unique_ptr<ConfigService> config_;           // Parent config loader (for scheduling decisions, etc.)
    std::unique_ptr<RealtimeScheduler> rtScheduler_;  // Parent applies scheduling to child PIDs

    // Concurrency/IPC infrastructure (parent side)
    IPCChannel ipcChannel_;   // Parent acts as server: startServer() + acceptClient()
};
