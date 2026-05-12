#include "concurrency/SharedRingBuffer.h"

#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <chrono>

namespace {
    // round up to 8 bytes for alignment
    inline uint32_t align8(uint32_t x) { return (x + 7u) & ~7u; }
}

SharedRingBuffer::SharedRingBuffer(const std::string& shmName,
                                   size_t capacityBytes,
                                   Role role)
    : shmName_(shmName), capacityBytes_(capacityBytes), role_(role)
{
    if (!mapShm(role_)) {
        // keep it simple: throw; you can swap for LoggingService if you prefer
        //throw std::runtime_error("SharedRingBuffer: failed to map shm");
    }
}

SharedRingBuffer::~SharedRingBuffer() { unmapShm(); }

bool SharedRingBuffer::mapShm(Role role) {
    int flags = (role == Role::Create) ? (O_CREAT | O_RDWR) : O_RDWR;

    fd_ = ::shm_open(shmName_.c_str(), flags, 0666);
    if (fd_ < 0) return false;

    const size_t totalSize = sizeof(LayoutHeader) + capacityBytes_;

    if (role == Role::Create) {
        if (::ftruncate(fd_, totalSize) != 0) return false;
    }

    base_ = ::mmap(nullptr, totalSize, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (base_ == MAP_FAILED) {
        base_ = nullptr;
        return false;
    }

    hdr_ = reinterpret_cast<LayoutHeader*>(base_);
    data_ = reinterpret_cast<uint8_t*>(base_) + sizeof(LayoutHeader);

    if (role == Role::Create) {
        std::memset(base_, 0, totalSize);
        hdr_->magic = kMagic;
        hdr_->version = kVersion;
        hdr_->capacityBytes = static_cast<uint32_t>(capacityBytes_);
        hdr_->writeOffset.store(0);
        hdr_->readOffset.store(0);
        hdr_->seq.store(0);
    } else {
        if (hdr_->magic != kMagic || hdr_->version != kVersion) return false;
    }

    return true;
}

void SharedRingBuffer::unmapShm() {
    if (base_) {
        const size_t totalSize = sizeof(LayoutHeader) + capacityBytes_;
        ::munmap(base_, totalSize);
        base_ = nullptr;
        hdr_ = nullptr;
        data_ = nullptr;
    }
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
    // Do NOT shm_unlink() here by default; let supervisor decide lifecycle.
}

uint64_t SharedRingBuffer::nowNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

bool SharedRingBuffer::push(uint32_t type, uint32_t seq, uint64_t tsNs,
                            const void* data, uint32_t sizeBytes)
{
    if (!hdr_ || !data_) return false;

    const uint32_t cap = hdr_->capacityBytes;
    const uint32_t recordSize = align8(static_cast<uint32_t>(sizeof(ItemHeader)) + sizeBytes);

    if (recordSize > cap) return false;

    uint32_t w = hdr_->writeOffset.load(std::memory_order_relaxed);
    uint32_t r = hdr_->readOffset.load(std::memory_order_acquire);

    // if not enough contiguous room at end, wrap to 0
    if (w + recordSize > cap) w = 0;

    // crude overwrite policy:
    // if write would collide with unread data, advance read (drop oldest)
    // This keeps "latest data wins" behavior.
    if (w <= r && (w + recordSize) > r) {
        // drop: move read to after this write region
        hdr_->readOffset.store((w + recordSize) % cap, std::memory_order_release);
    } else if (w > r && (w + recordSize) > cap && recordSize > r) {
        hdr_->readOffset.store((recordSize) % cap, std::memory_order_release);
    }

    ItemHeader ih{};
    ih.type = type;
    ih.seq = seq;
    ih.tsNs = tsNs ? tsNs : nowNs();
    ih.sizeBytes = sizeBytes;

    std::memcpy(data_ + w, &ih, sizeof(ih));
    std::memcpy(data_ + w + sizeof(ih), data, sizeBytes);

    hdr_->writeOffset.store((w + recordSize) % cap, std::memory_order_release);
    return true;
}

bool SharedRingBuffer::pop(ItemHeader& outHdr, std::vector<uint8_t>& outPayload) {
    if (!hdr_ || !data_) return false;

    const uint32_t cap = hdr_->capacityBytes;
    uint32_t r = hdr_->readOffset.load(std::memory_order_relaxed);
    uint32_t w = hdr_->writeOffset.load(std::memory_order_acquire);

    if (r == w) return false; // nothing new

    // If record crosses end (should not happen due to push wrap), handle conservatively:
    if (r + sizeof(ItemHeader) > cap) {
        // wrap
        hdr_->readOffset.store(0, std::memory_order_release);
        r = 0;
        if (r == w) return false;
    }

    ItemHeader ih{};
    std::memcpy(&ih, data_ + r, sizeof(ih));

    const uint32_t recordSize = align8(static_cast<uint32_t>(sizeof(ItemHeader)) + ih.sizeBytes);
    if (ih.sizeBytes > cap || recordSize > cap) {
        // corrupted; reset read to write
        hdr_->readOffset.store(w, std::memory_order_release);
        return false;
    }

    // if payload wraps, also conservative wrap:
    if (r + sizeof(ItemHeader) + ih.sizeBytes > cap) {
        hdr_->readOffset.store(0, std::memory_order_release);
        return false;
    }

    outPayload.resize(ih.sizeBytes);
    std::memcpy(outPayload.data(), data_ + r + sizeof(ItemHeader), ih.sizeBytes);

    outHdr = ih;
    hdr_->readOffset.store((r + recordSize) % cap, std::memory_order_release);
    return true;
}
