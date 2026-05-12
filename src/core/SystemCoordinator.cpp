#include "core/SystemCoordinator.h"
#include "core/ChildProcesses.h"

#include "services/LoggingService.h"
#include "services/ConfigService.h"
#include "concurrency/RealtimeScheduler.h"

#include <atomic>
#include <csignal>
#include <cerrno>
#include <cstring>
#include <chrono>
#include <thread>
#include <unistd.h>
#include <sys/wait.h>

// -------------------- Global Ctrl+C handling (parent only) --------------------
namespace {
    std::atomic<bool> g_stopFlag{false};

    void signalHandler(int signum) {
        if (signum == SIGINT || signum == SIGTERM) {
            g_stopFlag.store(true);
        }
    }

    // Helper: check if process exists
    bool isAlive(pid_t pid) {
        if (pid <= 0) return false;
        return (::kill(pid, 0) == 0);
    }
}

// -------------------- SystemCoordinator --------------------

SystemCoordinator::SystemCoordinator()
    : processLauncher_(nullptr), // ✅ now uses scheduler (must exist after config load)
      stopRequested_(false),
      config_(std::make_unique<ConfigService>("config.json")),
      rtScheduler_(nullptr),
      ipcChannel_("/tmp/ipc_channel.sock")
{
    std::signal(SIGINT,  signalHandler);
    std::signal(SIGTERM, signalHandler);

    LoggingService::instance().info("[SystemCoordinator] Initializing...");

    if (!config_->load()) {
        LoggingService::instance().error("[SystemCoordinator] Failed to load config.json");
        return;
    }

    LoggingService::instance().info("[SystemCoordinator] Configuration loaded.");

    // ✅ Create scheduler from loaded config
    rtScheduler_ = std::make_unique<RealtimeScheduler>(*config_);

    // ✅ Re-initialize launcher with scheduler so it can apply affinity/policy after fork()
    processLauncher_ = ProcessLauncher(rtScheduler_.get());

    // ✅ Apply scheduling policy to THIS process (the supervisor/parent)
    // This only works if config.json has processes.supervisor
    rtScheduler_->applyForProcess(::getpid(), "supervisor");
}

void SystemCoordinator::run() {
    LoggingService::instance().info("[SystemCoordinator] Starting children...");
    startChildren();

    LoggingService::instance().info("[SystemCoordinator] Entering supervision loop (Ctrl+C to stop).");
    supervisionLoop();

    LoggingService::instance().info("[SystemCoordinator] Stop requested. Shutting down...");
    shutdownChildren();

    LoggingService::instance().info("[SystemCoordinator] Shutdown complete.");
}

void SystemCoordinator::startChildren() {
    // Parent is IPC server before forking children
    ipcChannel_.startServer();

    sharedRing_ = std::make_unique<SharedRingBuffer>(
        SharedRingBuffer::kRingName, 
        64*1024*1024, 
        SharedRingBuffer::Role::Create
    );

    // Launch child processes (fork model)
    // Scheduler will be applied INSIDE ProcessLauncher (parent branch after fork)
    processLauncher_.launchProcess("camera_process",            childprocs::cameraDummyMain);
    processLauncher_.launchProcess("lidar_process",             childprocs::lidarDummyMain);
    processLauncher_.launchProcess("controller_comms_process",  childprocs::controllerCommsMain);
    processLauncher_.launchProcess("owc_process",               childprocs::OWClinkMain);

    // Accept one client connection (current IPCChannel limitation)
    // IMPORTANT: if acceptClient() blocks forever, Ctrl+C won't help unless
    // accept is made interruptible / has timeout. For now keep, but note risk.
    ipcChannel_.acceptClient();

    LoggingService::instance().info("[SystemCoordinator] Children launched.");
}

void SystemCoordinator::supervisionLoop() {
    LoggingService::instance().info("[SystemCoordinator] Supervisor loop started.");

    while (!g_stopFlag.load()) {
        // Optional: reap exited children without blocking (helps avoid zombies)
        processLauncher_.pollChildren();

        // receive() should return "" on timeout (non-fatal)
        std::string msg = ipcChannel_.receive();
        if (!msg.empty()) {
            std::cout << "[IPC RX] " << msg << std::endl;
        }

        // keep the loop responsive for Ctrl+C
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    LoggingService::instance().info("[SystemCoordinator] Stop requested, exiting supervision loop.");
}

void SystemCoordinator::shutdownChildren() {
    LoggingService::instance().info("[SystemCoordinator] Shutting down children...");

    // 1) SIGTERM all children
    for (const auto& child : processLauncher_.getChildren()) {
        pid_t pid = child.pid;
        if (pid <= 0) continue;

        LoggingService::instance().info("[SystemCoordinator] SIGTERM pid=" + std::to_string(pid));
        ::kill(pid, SIGTERM);
    }

    // 2) Give them time to exit (1 second total)
    for (int i = 0; i < 10; ++i) {
        bool anyAlive = false;
        for (const auto& child : processLauncher_.getChildren()) {
            if (isAlive(child.pid)) {
                anyAlive = true;
                break;
            }
        }

        if (!anyAlive) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    // 3) SIGKILL any remaining
    for (const auto& child : processLauncher_.getChildren()) {
        pid_t pid = child.pid;
        if (isAlive(pid)) {
            LoggingService::instance().warn("[SystemCoordinator] SIGKILL pid=" + std::to_string(pid));
            ::kill(pid, SIGKILL);
        }
    }

    // 4) Reap all children (prevents zombies)
    for (const auto& child : processLauncher_.getChildren()) {
        pid_t pid = child.pid;
        if (pid <= 0) continue;

        int status = 0;
        pid_t r = ::waitpid(pid, &status, 0);
        if (r == -1) {
            LoggingService::instance().error(
                "[SystemCoordinator] waitpid failed for pid=" + std::to_string(pid) +
                ": " + std::string(std::strerror(errno))
            );
        } else {
            LoggingService::instance().info(
                "[SystemCoordinator] Reaped pid=" + std::to_string(pid) +
                " status=" + std::to_string(status)
            );
        }
    }

    LoggingService::instance().info("[SystemCoordinator] All children shut down.");
}

