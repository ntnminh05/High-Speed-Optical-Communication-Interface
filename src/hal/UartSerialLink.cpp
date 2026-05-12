#include "hal/UartSerialLink.h"

#include <termios.h>
#include <unistd.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>

#include "services/LoggingService.h"

UartSerialLink::UartSerialLink()
    : fd_(-1) {}

UartSerialLink::~UartSerialLink() {
    close();
}

bool UartSerialLink::open(const std::string& device, int baudrate) {
    close();

    fd_ = ::open(device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd_ < 0) {
        LoggingService::instance().error(
            "[UartSerialLink] Failed to open " + device + ": " +
            std::strerror(errno)
        );
        return false;
    }

    if (!configurePort(fd_, baudrate)) {
        ::close(fd_);
        fd_ = -1;
        return false;
    }

    LoggingService::instance().info(
        "[UartSerialLink] Opened " + device + " @ " + std::to_string(baudrate)
    );
    return true;
}

void UartSerialLink::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool UartSerialLink::isOpen() const {
    return fd_ >= 0;
}

bool UartSerialLink::configurePort(int fd, int baudrate) {
    termios tty{};
    if (tcgetattr(fd, &tty) != 0) {
        LoggingService::instance().error(
            "[UartSerialLink] tcgetattr failed: " +
            std::string(std::strerror(errno))
        );
        return false;
    }

    cfmakeraw(&tty);

    speed_t speed = B115200;
    switch (baudrate) {
        case 9600: speed = B9600; break;
        case 19200: speed = B19200; break;
        case 38400: speed = B38400; break;
        case 57600: speed = B57600; break;
        case 115200: speed = B115200; break;
        default: speed = B115200; break;
    }

    cfsetispeed(&tty, speed);
    cfsetospeed(&tty, speed);

    // 8N1
    tty.c_cflag &= ~PARENB;
    tty.c_cflag &= ~CSTOPB;
    tty.c_cflag &= ~CSIZE;
    tty.c_cflag |= CS8;

    tty.c_cflag &= ~CRTSCTS;
    tty.c_cflag |= CREAD | CLOCAL;

    tty.c_lflag &= ~(ICANON | ECHO | ECHOE | ISIG);
    tty.c_iflag &= ~(IXON | IXOFF | IXANY);
    tty.c_oflag &= ~OPOST;

    tty.c_cc[VMIN]  = 0;
    tty.c_cc[VTIME] = 1;  // 0.1s

    if (tcsetattr(fd, TCSANOW, &tty) != 0) {
        LoggingService::instance().error(
            "[UartSerialLink] tcsetattr failed: " +
            std::string(std::strerror(errno))
        );
        return false;
    }

    return true;
}

bool UartSerialLink::writeBytes(const std::uint8_t* data, std::size_t len) {
    if (fd_ < 0) return false;
    ssize_t written = ::write(fd_, data, len);
    if (written < 0) {
        LoggingService::instance().error(
            "[UartSerialLink] writeBytes error: " +
            std::string(std::strerror(errno))
        );
        return false;
    }
    return static_cast<std::size_t>(written) == len;
}

std::size_t UartSerialLink::readBytes(std::uint8_t* buffer, std::size_t maxLen) {
    if (fd_ < 0) return 0;
    ssize_t n = ::read(fd_, buffer, maxLen);
    if (n < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        LoggingService::instance().error(
            "[UartSerialLink] readBytes error: " +
            std::string(std::strerror(errno))
        );
        return 0;
    }
    return static_cast<std::size_t>(n);
}

bool UartSerialLink::writeString(const std::string& s) {
    return writeBytes(reinterpret_cast<const std::uint8_t*>(s.data()), s.size());
}

bool UartSerialLink::readLine(std::string& outLine) {
    std::uint8_t tmp[256];
    std::size_t n = readBytes(tmp, sizeof(tmp));
    if (n == 0) {
        return false;
    }

    readBuffer_.append(reinterpret_cast<const char*>(tmp), n);

    auto pos = readBuffer_.find('\n');
    if (pos != std::string::npos) {
        outLine = readBuffer_.substr(0, pos);
        readBuffer_.erase(0, pos + 1);

        // Strip trailing '\r' if present (Teensy println sends \r\n)
        if (!outLine.empty() && outLine.back() == '\r') {
            outLine.pop_back();
        }

        return true;
    }

    return false;
}

