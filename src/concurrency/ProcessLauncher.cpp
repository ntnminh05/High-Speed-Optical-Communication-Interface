#include "concurrency/ProcessLauncher.h"
#include "services/LoggingService.h"
#include "concurrency/RealtimeScheduler.h"

#include <unistd.h>     // fork, _exit
#include <sys/wait.h>   // waitpid
#include <cstring>      // strerror
#include <errno.h>
#include <algorithm>

ProcessLauncher::ProcessLauncher(RealtimeScheduler* scheduler)
    : scheduler_(scheduler) {}

std::string ProcessLauncher::mapToConfigKey(const std::string& launchName) {
    // Adjust these mappings to match YOUR config.json keys
    if (launchName == "camera_process") return "camera";
    if (launchName == "lidar_process") return "lidar";
    if (launchName == "controller_comms_process") return "teensy_comms";
    if (launchName == "owc_process") return "owc";
    if (launchName == "supervisor") return "supervisor";

    LoggingService::instance().warn(
    "[ProcessLauncher] No explicit config mapping for '" + launchName +
    "', using fallback key '" + launchName + "'"
    );

    return launchName;
}

bool ProcessLauncher::launchProcess(const std::string& name, ChildEntryPoint entry) {
    pid_t pid = fork();

    if (pid < 0) {
        LoggingService::instance().error(
            "[ProcessLauncher] Failed to fork child '" + name +
            "': " + std::string(std::strerror(errno))
        );
        return false;
    }

    if (pid == 0) {
        // --- Child process branch ---
        LoggingService::instance().info(
            "[Child:" + name + "] Starting (pid=" + std::to_string(getpid()) + ")..."
        );

        int exitCode = 0;
        try {
            if (entry) exitCode = entry();
        } catch (const std::exception& ex) {
            LoggingService::instance().error(
                "[Child:" + name + "] Unhandled exception: " + std::string(ex.what())
            );
            exitCode = 1;
        } catch (...) {
            LoggingService::instance().error(
                "[Child:" + name + "] Unknown unhandled exception."
            );
            exitCode = 1;
        }

        LoggingService::instance().info(
            "[Child:" + name + "] Exiting with code " + std::to_string(exitCode)
        );
        _exit(exitCode);
    }

    // --- Parent branch ---
    LoggingService::instance().info(
        "[ProcessLauncher] Forked child '" + name +
        "' with pid " + std::to_string(pid)
    );

    children_.push_back(ChildProcessInfo{ name, pid });

    // ✅ Apply scheduling/affinity here (parent only)
    if (scheduler_) {
        const std::string key = mapToConfigKey(name);
        scheduler_->applyForProcess(pid, key);
    } else {
        LoggingService::instance().warn(
            "[ProcessLauncher] No RealtimeScheduler set; skipping scheduling for '" + name + "'"
        );
    }

    return true;
}

void ProcessLauncher::pollChildren() {
    int status = 0;

    while (true) {
        pid_t result = waitpid(-1, &status, WNOHANG);

        if (result == 0) {
            break;
        } else if (result < 0) {
            if (errno == ECHILD) break;

            LoggingService::instance().error(
                "[ProcessLauncher] waitpid error: " +
                std::string(std::strerror(errno))
            );
            break;
        } else {
            auto it = std::find_if(children_.begin(), children_.end(),
                                   [result](const ChildProcessInfo& c) {
                                       return c.pid == result;
                                   });

            std::string name = (it != children_.end()) ? it->name : "unknown";

            std::string msg = "[ProcessLauncher] Child '" + name +
                              "' (pid=" + std::to_string(result) + ") exited";

            if (WIFEXITED(status)) {
                msg += " with code " + std::to_string(WEXITSTATUS(status));
            } else if (WIFSIGNALED(status)) {
                msg += " due to signal " + std::to_string(WTERMSIG(status));
            }

            LoggingService::instance().info(msg);

            if (it != children_.end()) {
                children_.erase(it);
            }
        }
    }
}

