#pragma once
#include <cstdint>
#include <vector>
#include <string>

struct ChannelStats {
    uint64_t tx_packets;
    uint64_t rx_packets;
    uint64_t dropped_packets;
    bool link_up;
};

class IOWCChannel {
public:
    virtual ~IOWCChannel() = default;

    // Lifecycle
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;

    // Data Plane
    // Returns true if queued successfully
    virtual bool sendPacket(const uint8_t* data, size_t length) = 0;

    // Fills the provided vector with received packets. Returns count.
    virtual size_t receivePackets(std::vector<std::vector<uint8_t>>& out_batch) = 0;

    // Diagnostics
    virtual ChannelStats getStats() = 0;
};