#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <atomic>

class SharedRingBuffer {
public:
    enum class Role { Create, Open };
    static constexpr const char* kRingName = "/uav_ring";
    struct ItemHeader {
        uint32_t type;       // e.g. 1=camera, 2=lidar
        uint32_t seq;        // monotonic sequence
        uint64_t tsNs;       // timestamp
        uint32_t sizeBytes;  // payload size
        uint32_t reserved;
    };

    SharedRingBuffer(const std::string& shmName,
                     size_t capacityBytes,
                     Role role);

    ~SharedRingBuffer();

    SharedRingBuffer(const SharedRingBuffer&) = delete;
    SharedRingBuffer& operator=(const SharedRingBuffer&) = delete;

    // Producer API
    bool push(uint32_t type, uint32_t seq, uint64_t tsNs,
              const void* data, uint32_t sizeBytes);

    // Consumer API (non-blocking)
    // Returns false if no new item available.
    bool pop(ItemHeader& outHdr, std::vector<uint8_t>& outPayload);

private:
    struct LayoutHeader {
        uint32_t magic;
        uint32_t version;
        uint32_t capacityBytes;

        std::atomic<uint32_t> writeOffset;  // byte offset in data[]
        std::atomic<uint32_t> readOffset;   // byte offset in data[]
        std::atomic<uint32_t> seq;          // global sequence
    };

    bool mapShm(Role role);
    void unmapShm();

    static uint64_t nowNs();

    std::string shmName_;
    size_t capacityBytes_;
    Role role_;

    int fd_ = -1;
    void* base_ = nullptr;

    LayoutHeader* hdr_ = nullptr;
    uint8_t* data_ = nullptr;

    static constexpr uint32_t kMagic = 0x52554246; // 'RUBF'
    static constexpr uint32_t kVersion = 1;
};
