#include "hal/IntelDPDKChannel.h"
extern "C" {
    #include <rte_eal.h>
    #include <rte_lcore.h>
    #include <rte_ethdev.h>
}
#include <iostream>
#include <cstring>

IntelDPDKChannel::IntelDPDKChannel(uint16_t port_id) 
    : port_id_(port_id), mbuf_pool_(nullptr), initialized_(false) {}

IntelDPDKChannel::~IntelDPDKChannel() { shutdown(); }

bool IntelDPDKChannel::initialize() {
   if (initialized_) return true;

    // 1. Better EAL Argument handling
    // We use a static array to ensure memory stays valid during init
    static const char* args[] = {
        "uav_fso_app",
        "-l", "0-1",       // Use cores 0 and 1
        "-n", "4",         // Memory channels
        "--proc-type=auto", // Critical for avoiding tailq conflicts
        "--file-prefix=uav" // Isolates this DPDK process
    };
    int arg_count = sizeof(args) / sizeof(args[0]);

    if (rte_eal_init(arg_count, (char**)args) < 0) {
        std::cerr << "[HAL] EAL Init Failed: " << rte_strerror(rte_errno) << std::endl;
        return false;
    }

    // 2. Create Mempool with safer sizing
    // Reduce 8191 to a power-of-2 minus 1 (like 4095 or 8191) for efficiency
    mbuf_pool_ = rte_pktmbuf_pool_create("FSO_POOL", 4095, 250, 0, 
                                         RTE_MBUF_DEFAULT_BUF_SIZE, rte_socket_id());
    
    if (!mbuf_pool_) {
        // If it already exists, just look it up
        mbuf_pool_ = rte_mempool_lookup("FSO_POOL");
        if (!mbuf_pool_) {
            std::cerr << "[HAL] Mempool Allocation Failed!" << std::endl;
            return false;
        }
    }

    // 3. Configure Port
    struct rte_eth_conf port_conf = {};
    port_conf.rxmode.max_lro_pkt_size = RTE_ETHER_MAX_LEN;

    if (rte_eth_dev_configure(port_id_, 1, 1, &port_conf) < 0) return false;

    if (rte_eth_rx_queue_setup(port_id_, 0, RX_RING_SIZE, rte_eth_dev_socket_id(port_id_), NULL, mbuf_pool_) < 0) return false;
    if (rte_eth_tx_queue_setup(port_id_, 0, TX_RING_SIZE, rte_eth_dev_socket_id(port_id_), NULL) < 0) return false;

    if (rte_eth_dev_start(port_id_) < 0) return false;
    rte_eth_promiscuous_enable(port_id_);

    initialized_ = true;
    std::cout << "[HAL] Intel X710 Initialized." << std::endl;
    return true;
}

void IntelDPDKChannel::shutdown() {
    if (initialized_) {
        rte_eth_dev_stop(port_id_);
        rte_eth_dev_close(port_id_);
        initialized_ = false;
    }
}


bool IntelDPDKChannel::sendPacket(const uint8_t* data, size_t length) {
    if (!initialized_) return false;

    struct rte_mbuf* m = rte_pktmbuf_alloc(mbuf_pool_);
    if (!m) return false; // Hardware busy/Full

    // Add Ethernet Header
    struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
    struct rte_ether_addr my_addr;
    rte_eth_macaddr_get(port_id_, &my_addr);
    
    eth->src_addr = my_addr;
    eth->dst_addr = my_addr; // Loopback or set Broadcast (ff:ff...)
    eth->ether_type = rte_cpu_to_be_16(0x0800); // Or custom type

    // Add Payload
    char* payload_ptr = (char*)(eth + 1);
    rte_memcpy(payload_ptr, data, length);

    // Set lengths
    size_t pkt_len = sizeof(struct rte_ether_hdr) + length;
    m->data_len = pkt_len;
    m->pkt_len = pkt_len;

    // Burst Send (Blocking loop for safety, or return false to let Manager handle retry)
    // Here we try once.
    if (rte_eth_tx_burst(port_id_, 0, &m, 1) == 0) {
        rte_pktmbuf_free(m);
        return false;
    }

    return true;
}

size_t IntelDPDKChannel::receivePackets(std::vector<std::vector<uint8_t>>& out_batch) {
    if (!initialized_) return 0;

    struct rte_mbuf* bufs[BURST_SIZE];
    uint16_t nb_rx = rte_eth_rx_burst(port_id_, 0, bufs, BURST_SIZE);

    for (int i = 0; i < nb_rx; i++) {
        struct rte_mbuf* m = bufs[i];
        
        // Skip Eth Header
        struct rte_ether_hdr* eth = rte_pktmbuf_mtod(m, struct rte_ether_hdr*);
        uint8_t* payload = (uint8_t*)(eth + 1);
        size_t len = m->data_len - sizeof(struct rte_ether_hdr);

        // Copy to vector (Architecture Tradeoff: Copy overhead vs Clean Abstraction)
        out_batch.emplace_back(payload, payload + len);
        
        rte_pktmbuf_free(m);
    }
    return nb_rx;
}

ChannelStats IntelDPDKChannel::getStats() {
    struct rte_eth_stats s;
    rte_eth_stats_get(port_id_, &s);
    return { s.opackets, s.ipackets, s.imissed, true };
}