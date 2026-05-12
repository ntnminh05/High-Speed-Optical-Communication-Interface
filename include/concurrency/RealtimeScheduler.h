#pragma once

#include <string>
#include <unordered_map>
#include <vector>
#include <sys/types.h>

class ConfigService;

struct SchedulingConfig {
    int policy;               // SCHED_FIFO / SCHED_RR / SCHED_OTHER
    int priority;             // 1–99 for RT, 0 for SCHED_OTHER
    std::vector<int> cpus;    // e.g. {1}
};

class RealtimeScheduler {
public:
    explicit RealtimeScheduler(const ConfigService& cfg);

    // processName: "camera", "lidar", "teensy_comms", "owc", "supervisor"
    bool applyForProcess(pid_t pid, const std::string& processName) const;
    bool applyForCurrentThread(const std::string &name) const;

private:
    const ConfigService& cfg_;
    std::unordered_map<std::string, SchedulingConfig> configs_;

    void loadProcessConfig(const std::string& name);
    static int policyFromString(const std::string& s);
};

