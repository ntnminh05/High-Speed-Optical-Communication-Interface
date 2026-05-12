#include "concurrency/RealtimeScheduler.h"
#include "services/ConfigService.h"
#include "services/LoggingService.h"

#include <nlohmann/json.hpp>
#include <sched.h>      // sched_setscheduler, sched_setaffinity
#include <errno.h>
#include <string.h>     // strerror

RealtimeScheduler::RealtimeScheduler(const ConfigService& cfg)
    : cfg_(cfg)
{
    // Load configs for all known processes. If a key is missing, we just skip it.
    loadProcessConfig("camera");
    loadProcessConfig("lidar");
    loadProcessConfig("teensy_comms");
    loadProcessConfig("owc");
    loadProcessConfig("supervisor");
    loadProcessConfig("owc_tx");
    loadProcessConfig("owc_rx");
}

int RealtimeScheduler::policyFromString(const std::string& s) {
    if (s == "SCHED_FIFO")  return SCHED_FIFO;
    if (s == "SCHED_RR")    return SCHED_RR;
    if (s == "SCHED_OTHER") return SCHED_OTHER;

    LoggingService::instance().error(
        "[RealtimeScheduler] Unknown policy string: " + s
    );
    return SCHED_OTHER;
}

void RealtimeScheduler::loadProcessConfig(const std::string& name) {
    // Use ConfigService to get the underlying JSON
    const nlohmann::json& root = cfg_.rawJson();  // we’ll add rawJson() in a moment

    if (!root.contains("processes") || !root["processes"].contains(name)) {
        LoggingService::instance().warn(
            "[RealtimeScheduler] No scheduling config for process '" + name + "'"
        );
        return;
    }

    const auto& j = root["processes"][name];

    SchedulingConfig sc;
    sc.policy   = policyFromString(j.value("policy", "SCHED_OTHER"));
    sc.priority = j.value("priority", 0);
    sc.cpus     = j.value("cpu_affinity", std::vector<int>{});

    if (sc.cpus.empty()) {
        LoggingService::instance().warn(
            "[RealtimeScheduler] Process '" + name + "' has empty cpu_affinity; "
            "it will not be pinned."
        );
    }

    configs_[name] = std::move(sc);
}

bool RealtimeScheduler::applyForProcess(pid_t pid, const std::string& processName) const {
    LoggingService::instance().info(
        "[RealtimeScheduler] applyForProcess for '" + processName +
        "', pid=" + std::to_string(pid));

    auto it = configs_.find(processName);
    if (it == configs_.end()) {
        LoggingService::instance().warn(
            "[RealtimeScheduler] No scheduling config for '" + processName + "', skipping");
        return false;
    }

    const auto& cfg = it->second;

    // Log the process scheduling policy
    LoggingService::instance().info(
        "[RealtimeScheduler] Applying policy for '" + processName + "': " +
        std::to_string(cfg.policy) + " with priority " + std::to_string(cfg.priority));

    // Affinity
    if (!cfg.cpus.empty()) {
        cpu_set_t set;
        CPU_ZERO(&set);
        for (int cpu : cfg.cpus) {
            CPU_SET(cpu, &set);
        }

        errno = 0;
        if (sched_setaffinity(pid, sizeof(set), &set) != 0) {
            LoggingService::instance().error(
                "[RealtimeScheduler] sched_setaffinity failed for '" + processName +
                "': " + std::string(strerror(errno)));
        } else {
            LoggingService::instance().info(
                "[RealtimeScheduler] Affinity set for '" + processName + "'");
        }
    }

    // Policy + priority
    struct sched_param sp{};
    sp.sched_priority = cfg.priority;

    errno = 0;
    if (sched_setscheduler(pid, cfg.policy, &sp) != 0) {
        LoggingService::instance().error(
            "[RealtimeScheduler] sched_setscheduler failed for '" + processName +
            "': " + std::string(strerror(errno)));
        return false;
    }

    LoggingService::instance().info(
        "[RealtimeScheduler] Scheduler set for '" + processName + "'");
    return true;
}

bool RealtimeScheduler::applyForCurrentThread(const std::string& name) const {
    auto it = configs_.find(name);
    if (it == configs_.end()) {
        LoggingService::instance().warn(
            "[RealtimeScheduler] No scheduling config for thread '" + name + "'"
        );
        return false;
    }

    const auto& cfg = it->second;

    cpu_set_t set;
    CPU_ZERO(&set);
    for (int cpu : cfg.cpus) {
        CPU_SET(cpu, &set);
    }

    // Apply affinity to *this thread*
    if (!cfg.cpus.empty()) {
        if (pthread_setaffinity_np(pthread_self(), sizeof(set), &set) != 0) {
            LoggingService::instance().error(
                "[RealtimeScheduler] pthread_setaffinity_np failed for thread '" + name + "'"
            );
            return false;
        }
    }

    // Apply scheduling policy
    sched_param sp{};
    sp.sched_priority = cfg.priority;

    if (pthread_setschedparam(pthread_self(), cfg.policy, &sp) != 0) {
        LoggingService::instance().error(
            "[RealtimeScheduler] pthread_setschedparam failed for thread '" + name + "'"
        );
        return false;
    }

    LoggingService::instance().info(
        "[RealtimeScheduler] Scheduler set for thread '" + name + "'"
    );

    return true;
}



