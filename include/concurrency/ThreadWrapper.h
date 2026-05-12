#pragma once

#include <thread>
#include <functional>
#include <memory>

class ThreadWrapper {
public:
    // Constructor to accept a task (function to run in a thread)
    explicit ThreadWrapper(std::function<void()> task)
        : task_(task), thread_(nullptr) {}

    // Start the thread
    void start() {
        if (!thread_) {
            thread_ = std::make_unique<std::thread>(task_);
        }
    }

    // Join the thread (wait for it to finish)
    void join() {
        if (thread_ && thread_->joinable()) {
            thread_->join();
        }
    }

    // Destructor to ensure thread is joined before object destruction
    ~ThreadWrapper() {
        join();  // Make sure the thread is joined before destruction
    }

private:
    std::function<void()> task_;              // Task to be executed by the thread
    std::unique_ptr<std::thread> thread_;     // The actual thread
};
