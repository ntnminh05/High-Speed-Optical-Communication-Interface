#pragma once

#include <string>
#include <vector>
#include <unistd.h>

class RealtimeScheduler; // forward declare

class ProcessLauncher {
public:
    using ChildEntryPoint = int (*)();

    struct ChildProcessInfo {
        std::string name;
        pid_t pid;
    };

    explicit ProcessLauncher(RealtimeScheduler* scheduler = nullptr);

    bool launchProcess(const std::string& name, ChildEntryPoint entry);

    const std::vector<ChildProcessInfo>& getChildren() const { return children_; }

    void pollChildren();

private:
    RealtimeScheduler* scheduler_;
    std::vector<ChildProcessInfo> children_;

    // maps launch name -> config.json process key
    static std::string mapToConfigKey(const std::string& launchName);
};
