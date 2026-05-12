#include "concurrency/IPCChannel.h"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <cstring>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <sys/time.h>
#include <poll.h>
#include <thread>
#include <chrono>

// Helper: build sockaddr_un safely
static sockaddr_un make_addr(const std::string& path) {
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, path.c_str(), sizeof(addr.sun_path) - 1);
    return addr;
}

// Helper: pick the active fd (server uses clientSocket_, client uses socket_)
static int active_fd(int socket_fd, int client_fd) {
    return (client_fd != -1) ? client_fd : socket_fd;
}

IPCChannel::IPCChannel(const std::string& socketPath)
    : socketPath_(socketPath), socket_(-1), clientSocket_(-1)
{
    // Do NOT bind in the constructor.
    // Same class is used as server (parent) and client (children).
}

void IPCChannel::setRecvTimeoutMs(int ms) {
    // Apply timeout to whichever FD is currently active.
    int fd = active_fd(socket_, clientSocket_);
    if (fd == -1) return;

    timeval tv{};
    tv.tv_sec  = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;

    if (::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
        perror("setsockopt SO_RCVTIMEO failed");
    }
}

void IPCChannel::startServer() {
    if (socket_ != -1) return; // already started

    socket_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (socket_ == -1) {
        perror("Socket creation failed");
        std::exit(1);
    }

    // Important: remove stale socket file first
    ::unlink(socketPath_.c_str());

    sockaddr_un addr = make_addr(socketPath_);

    if (::bind(socket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        perror("Bind failed");
        std::exit(1);
    }

    if (::listen(socket_, 4) == -1) {
        perror("Listen failed");
        std::exit(1);
    }
}

void IPCChannel::acceptClient() {
    if (socket_ == -1) {
        std::fprintf(stderr, "acceptClient() called but server not started\n");
        std::exit(1);
    }

    // Make accept interrupt-friendly and not “forever blocking”.
    // We poll the listening socket in short intervals so Ctrl+C (SIGINT) can break the app.
    while (true) {
        pollfd pfd{};
        pfd.fd = socket_;
        pfd.events = POLLIN;

        int pr = ::poll(&pfd, 1, 100); // 100ms
        if (pr == 0) {
            // timeout -> try again (lets outer program stay responsive)
            continue;
        }
        if (pr < 0) {
            if (errno == EINTR) {
                // interrupted by signal (Ctrl+C) -> return to caller so it can shut down
                return;
            }
            perror("poll() failed");
            std::exit(1);
        }

        // Ready -> accept
        int fd = ::accept(socket_, nullptr, nullptr);
        if (fd == -1) {
            if (errno == EINTR) {
                // interrupted by signal -> return, don't exit
                return;
            }
            perror("Accept failed");
            std::exit(1);
        }

        // If you want only one client at a time, store it
        if (clientSocket_ != -1) {
            ::close(clientSocket_);
        }
        clientSocket_ = fd;

        // Now timeout applies to the accepted client socket (active fd)
        setRecvTimeoutMs(100);
        return;
    }
}

void IPCChannel::connectToServer(int retryCount, int retryDelayMs) {
    if (socket_ != -1) return; // already created/connected

    socket_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (socket_ == -1) {
        perror("Socket creation failed");
        std::exit(1);
    }

    sockaddr_un addr = make_addr(socketPath_);

    for (int i = 0; i < retryCount; ++i) {
        if (::connect(socket_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
            // Now timeout applies to socket_ (active fd in client mode)
            setRecvTimeoutMs(100);
            return;
        }

        if (errno == EINTR) {
            // If interrupted by signal, return so caller can exit cleanly
            return;
        }

        // retry on common startup races
        std::this_thread::sleep_for(std::chrono::milliseconds(retryDelayMs));
    }

    perror("Connect failed");
    std::exit(1);
}

void IPCChannel::send(const std::string& data) {
    int fd = active_fd(socket_, clientSocket_);
    if (fd == -1) {
        std::fprintf(stderr, "send() called but no socket is open\n");
        return; // do not kill the whole process
    }

    ssize_t s = ::send(fd, data.c_str(), data.size(), 0);
    if (s == -1) {
        if (errno == EPIPE || errno == ECONNRESET) {
            // peer closed -> don't crash the whole program
            return;
        }
        perror("Send failed");
        std::exit(1);
    }
}

std::string IPCChannel::receive() {
    int fd = active_fd(socket_, clientSocket_);
    if (fd == -1) return {};

    char buffer[256];
    ssize_t bytesReceived = ::recv(fd, buffer, sizeof(buffer), 0);

    if (bytesReceived == -1) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return {}; // timeout: no data
        }
        if (errno == EINTR) {
            return {}; // interrupted by signal, allow clean shutdown
        }
        perror("Receive failed");
        std::exit(1);
    }

    if (bytesReceived == 0) {
        // peer closed
        return {};
    }

    return std::string(buffer, bytesReceived);
}

IPCChannel::~IPCChannel() {
    if (clientSocket_ != -1) {
        ::close(clientSocket_);
        clientSocket_ = -1;
    }
    if (socket_ != -1) {
        ::close(socket_);
        socket_ = -1;
    }

    // Do NOT unlink here.
    // Unlinking is done in startServer() before bind().
    // This avoids races and accidental deletion by child/client destructors.
}
