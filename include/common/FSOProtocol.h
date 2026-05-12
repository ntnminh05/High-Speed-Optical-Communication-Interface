#pragma once
#include <cstdint>
#include "interfaces/ILidar.h"
// 1. Packet Types
enum class FSODataType : uint8_t {
    HEARTBEAT       = 0x00,
    VIDEO_H264      = 0x01,
    LIDAR_POINT     = 0x02,
    GAS_READING     = 0x03,
    TELEMETRY       = 0x04
};

// 2. The Lidar Point Structure
// struct LidarPoint {
//     float angle_deg;   // angle in degrees
//     float distance_m;  // distance in meters
//     uint8_t quality;
// };

struct GasReadingPayload {
    uint32_t sample_id;     // monotonically increasing id
    uint64_t ts_us;         // timestamp (microseconds)
    float gas_ppm;          // mock/main value
    float temperature_c;    // optional
    float humidity_pct;     // optional
};

// 3. The Protocol Header (Appended after Ethernet Header)
struct __attribute__((packed)) FSOPacketHeader {
    uint16_t magic_word;    // 0xFA50
    uint8_t  version;       // 1
    FSODataType type;       // VIDEO, LIDAR, etc.
    
    uint32_t frame_id;      // Video Frame # or Lidar Scan #
    uint32_t seq_num;       // Packet sequence number within that frame
    uint16_t payload_len;   // Size of data following this header
    
    uint8_t  is_eof;        // 1 if this is the last packet of the frame
    uint8_t  reserved[3];   // Alignment padding
    uint64_t timestamp_us;  // Sensor timestamp
};

// Constants
static const uint16_t FSO_MAGIC_WORD = 0xFA50;
static const size_t MAX_PAYLOAD_SIZE = 1400; // Fits in standard MTU