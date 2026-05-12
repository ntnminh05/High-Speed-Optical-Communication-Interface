#include "managers/OWCManager.h"
#include <iostream>
#include <cstring>
#include <chrono>

OWCManager::OWCManager(std::unique_ptr<IOWCChannel> channel,SharedRingBuffer* ring,
        RealtimeScheduler* scheduler,ConfigService* config)
    : channel_(std::move(channel)),ring_(ring),scheduler_(scheduler),config_(config) {}

OWCManager::~OWCManager() { stop(); }


bool OWCManager::start() {
    if (!channel_->initialize()) 
    {
        LoggingService::instance().error("[OWCManager] Channel init failed");
        return false;
    }
    running_ = true;
    rx_thread_ = std::thread(&OWCManager::rxLoop, this);
    tx_thread_ = std::thread(&OWCManager::txLoop, this);

    
   

    
    LoggingService::instance().info("[OWCManager] RX/TX threads started");
    return true;
}

void OWCManager::stop() {
    running_ = false;
    if (rx_thread_.joinable()) rx_thread_.join();
    if (tx_thread_.joinable()) tx_thread_.join();
    channel_->shutdown();
}

void OWCManager::sendCameraFrame(const std::vector<uint8_t>& frame_data, uint32_t frame_id) {
    sendFragmented(FSODataType::VIDEO_H264, frame_id, frame_data.data(), frame_data.size());
    LoggingService::instance().info(
        "[OWCManager] Sent camera frame"
    );
}

void OWCManager::sendLidarScan(const std::vector<LidarPoint>& points, uint32_t scan_id) {
    size_t size = points.size() * sizeof(LidarPoint);
    const uint8_t* data = reinterpret_cast<const uint8_t*>(points.data());
    sendFragmented(FSODataType::LIDAR_POINT, scan_id, data, size);
    LoggingService::instance().info(
        "[OWCManager] Sent lidar scan with"
    );
}

void OWCManager::sendGasReading(const GasReadingPayload& gas) {
    const uint8_t* data = reinterpret_cast<const uint8_t*>(&gas);
    sendFragmented(FSODataType::GAS_READING, gas.sample_id, data, sizeof(GasReadingPayload));
    LoggingService::instance().info("[OWCManager] Sent Gas readings");
}

void OWCManager::sendFragmented(FSODataType type, uint32_t frame_id, const uint8_t* data, size_t total_len) {
    size_t offset = 0;
    uint32_t seq = 0;

    // Buffer for Header + Payload
    // We reuse this to avoid reallocation
    std::vector<uint8_t> packet_buffer;
    packet_buffer.reserve(sizeof(FSOPacketHeader) + MAX_PAYLOAD_SIZE);

    while (offset < total_len) {
        size_t chunk_len = std::min(MAX_PAYLOAD_SIZE, total_len - offset);
        bool is_last = (offset + chunk_len >= total_len);

        // 1. Construct Header
        FSOPacketHeader header;
        header.magic_word = FSO_MAGIC_WORD;
        header.version = 1;
        header.type = type;
        header.frame_id = frame_id;
        header.seq_num = seq++;
        header.payload_len = chunk_len;
        header.is_eof = is_last ? 1 : 0;
        header.timestamp_us = 0; // TODO: Get system time

        // 2. Assemble Packet (Header + Data)
        packet_buffer.clear();
        const uint8_t* header_ptr = reinterpret_cast<const uint8_t*>(&header);
        packet_buffer.insert(packet_buffer.end(), header_ptr, header_ptr + sizeof(header));
        packet_buffer.insert(packet_buffer.end(), data + offset, data + offset + chunk_len);

        // 3. Send via Hardware Interface
        // Retry loop could go here
        channel_->sendPacket(packet_buffer.data(), packet_buffer.size());

        offset += chunk_len;
    }
}

void OWCManager::rxLoop() {
    scheduler_->applyForCurrentThread("owc_rx");
     LoggingService::instance().info("[OWCManager] RX thread started");
    std::vector<std::vector<uint8_t>> batch;
    
    while (running_) {
        batch.clear();
        size_t count = channel_->receivePackets(batch);
        
        if (count > 0) {
            // Process incoming packets...
            // Extract FSOHeader, check type, reassemble video...
             std::cout << "[Manager] Rx " << count << " packets\n";
              
        }
    }
}

void OWCManager::txLoop() {
     scheduler_->applyForCurrentThread("owc_tx");
    LoggingService::instance().info("[OWCManager] TX thread started");

    SharedRingBuffer::ItemHeader hdr{};
    std::vector<uint8_t> payload;

    while (running_) {
        if (!ring_->pop(hdr, payload)) {
            continue;
        }

      switch (hdr.type) {
        case 1: {
            // camera bytes
            if (!payload.empty()) {
                sendCameraFrame(payload, hdr.seq);
            }
            break;
        }
        case 2: {
            // lidar points
            if (payload.empty()) break;

            if(payload.size() % sizeof(LidarPoint) != 0) {
                std::cout << "[OWCManager] Lidar payload size mismatch: "
                          << payload.size() << " bytes\n";
                break;
            }

            size_t n = payload.size() / sizeof(LidarPoint);
            const LidarPoint* p = reinterpret_cast<const LidarPoint*>(payload.data());

            // Copy into vector<LidarPoint> for the send API
            std::vector<LidarPoint> pts;
            pts.assign(p, p + n);

            sendLidarScan(pts, hdr.seq);
            break;
        }
        case 3: {
            // gas readings
            if (!payload.empty()) {
                GasReadingPayload gas{};
                std::memcpy(&gas, payload.data(), sizeof(gas));
                sendGasReading(gas);
            }
             break;
        }
           
        default:
            // Unknown type — ignore
            break;
        }
    }

    LoggingService::instance().info("[OWCManager] TX thread exiting");
}