#pragma once

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <string>
#include <iostream>
#include <thread>
#include <chrono>

class IPCChannel {
public:
    explicit IPCChannel(const std::string& socketPath);

    void connect();
    void send(const std::string& data);
    void startServer();
    void acceptClient();
    void connectToServer(int retryCount=50, int retryDelayMs=100);
    void setRecvTimeoutMs(int ms);
    std::string receive();

    ~IPCChannel();

private:
    int socket_;
    int clientSocket_;
    std::string socketPath_;
};
