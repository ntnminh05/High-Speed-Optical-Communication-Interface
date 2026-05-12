#pragma once
#include "interfaces/IOWCChannel.h"

// Forward declarations to avoid exposing DPDK headers to the whole system
struct rte_mempool;

class IntelDPDKChannel : public IOWCChannel {
public:
    explicit IntelDPDKChannel(uint16_t port_id);
    ~IntelDPDKChannel() override;

    bool initialize() override;
    void shutdown() override;
    bool sendPacket(const uint8_t* data, size_t length) override;
    size_t receivePackets(std::vector<std::vector<uint8_t>>& out_batch) override;
    ChannelStats getStats() override;
    uint16_t getportid(){return port_id_;};

private:
    uint16_t port_id_;
    struct rte_mempool* mbuf_pool_;
    bool initialized_;
    
    // DPDK Config
    static const uint16_t RX_RINGS = 1;
    static const uint16_t TX_RINGS = 1;
    static const uint16_t RX_RING_SIZE = 1024;
    static const uint16_t TX_RING_SIZE = 1024;
    static const uint16_t BURST_SIZE = 64;
};