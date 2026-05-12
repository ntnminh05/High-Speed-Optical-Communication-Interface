#include "managers/ControllerCommsMgr.h"
#include "services/LoggingService.h"

#include <thread>
#include <chrono>

ControllerCommsMgr::ControllerCommsMgr(std::unique_ptr<ISerialLink> link,
                                       ConfigService* config,
                                       SharedRingBuffer* ring)
    : link_(std::move(link)),
      config_(config),
      ring_(ring) {}



static uint64_t now_us() {
    using namespace std::chrono;
    return duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
}


bool ControllerCommsMgr::loadConfig() {
    if (!config_) {
        LoggingService::instance().error("[ControllerCommsMgr] ConfigService is null");
        return false;
    }

    device_ = config_->getString("controller.uart.device");
    if (device_.empty()) {
        device_ = "/dev/ttyTHS1";  // adjust if needed
    }

    baudrate_ = config_->getInt("controller.uart.baud");
    if (baudrate_ <= 0) {
        baudrate_ = 115200;
    }

    LoggingService::instance().info(
        "[ControllerCommsMgr] Config: device=" + device_ +
        ", baud=" + std::to_string(baudrate_)
    );

    return true;
}

bool ControllerCommsMgr::init() {
    if (!loadConfig()) return false;

    if (!link_) {
        LoggingService::instance().error("[ControllerCommsMgr] SerialLink is null");
        return false;
    }

    if (!link_->open(device_, baudrate_)) {
        LoggingService::instance().error("[ControllerCommsMgr] Failed to open UART link");
        return false;
    }

    return true;
}

void ControllerCommsMgr::publishGasReadings(float ppm, float tempC, float humPct) {
    if (!ring_) return; // assuming you added SharedRingBuffer* ring_ like camera/lidar

    static uint32_t sampleId = 0;
    GasReadingPayload payload{};
    payload.sample_id = ++sampleId;
    payload.ts_us = now_us();
    payload.gas_ppm = ppm;
    payload.temperature_c = tempC;
    payload.humidity_pct = humPct;

    // type 3 = GAS (matches your enum mapping plan)
    // IMPORTANT: use your ring push signature (type, seq, tsNs, payloadPtr, payloadLen)
    ring_->push(
        3,                         // type: gas
        payload.sample_id,         // sequence/sample id
        0,                         // tsNs (0 => ring uses its own clock)
        reinterpret_cast<const uint8_t*>(&payload),
        static_cast<uint32_t>(sizeof(payload))
    );
    LoggingService::instance().info(
        "[ControllerCommsMgr] Published Gas Reading: ppm=" + std::to_string(ppm) +
        ", tempC=" + std::to_string(tempC) +
        ", humPct=" + std::to_string(humPct)
    );
}

bool ControllerCommsMgr::parseGasLine(const std::string& line, float& ppm, float& temp, float& hum, bool& gotAny) {
    ppm = 0.f; temp = 0.f; hum = 0.f;
    gotAny = false;

    // Make a copy and normalize separators to spaces
    std::string s = line;
    for (char& c : s) {
        if (c == ',' || c == ';') c = ' ';
    }

    // Tokenize
    std::istringstream iss(s);
    std::string tok;
    iss >> tok; // "GAS"
    if (tok.find("GAS") == std::string::npos) return false;

    // Try key=value tokens first
    while (iss >> tok) {
        auto eq = tok.find('=');
        if (eq != std::string::npos) {
            std::string key = tok.substr(0, eq);
            std::string val = tok.substr(eq + 1);

            auto toLower = [](std::string x){
                for (char& c: x) c = (char)std::tolower((unsigned char)c);
                return x;
            };
            key = toLower(key);

            try {
                float f = std::stof(val);
                if (key == "ppm" || key == "gas" || key == "gas_ppm") { ppm = f; gotAny = true; }
                else if (key == "temp" || key == "t" || key == "temperature") { temp = f; gotAny = true; }
                else if (key == "hum" || key == "h" || key == "humidity") { hum = f; gotAny = true; }
            } catch (...) {}
            continue;
        }

        // Otherwise: raw numbers in order (ppm, temp, hum)
        try {
            float f = std::stof(tok);
            if (!gotAny) { ppm = f; gotAny = true; }
            else if (temp == 0.f) { temp = f; gotAny = true; }
            else { hum = f; gotAny = true; }
        } catch (...) {}
    }

    return true;
}


void ControllerCommsMgr::handleIncomingLine(const std::string& line) {
    LoggingService::instance().info("[ControllerCommsMgr] RX: " + line);

    if (line.rfind("TEENSY_STATUS", 0) == 0) {
        // later: parse status
    } else if (line.rfind("TEENSY_PONG", 0) == 0) {
        // reply to ping, so link is alive
    } else if (line.rfind("TEENSY_BOOT", 0) == 0) {
        // power-on message
    } else if (line.rfind("GAS", 0) == 0 || line.find(" GAS") != std::string::npos) {
        float ppm=0.f, temp=0.f, hum=0.f;
        bool gotAny=false;

        (void)parseGasLine(line, ppm, temp, hum, gotAny);

        // If no numeric data yet (because Teensy format not finalized), mock it
        if (!gotAny) {
            // simple stable mock values
            static float mockPpm = 200.f;
            mockPpm += 1.0f;
            ppm = mockPpm;
            temp = 25.0f;
            hum  = 45.0f;
        }

        publishGasReadings(ppm, temp, hum);
    }
}

void ControllerCommsMgr::runLoop(std::atomic<bool>& stopFlag) {
    LoggingService::instance().info("[ControllerCommsMgr] Entering runLoop()");

    int pingCounter = 0;
    auto lastPing = std::chrono::steady_clock::now();

    while (!stopFlag.load()) {
        // 1) Periodic ping Jetson -> Teensy (for testing)
        auto now = std::chrono::steady_clock::now();
        // if (std::chrono::duration_cast<std::chrono::seconds>(now - lastPing).count() >= 2) {
        //     lastPing = now;
        //     std::string msg = "JETSON_PING " + std::to_string(pingCounter++) + "\n";
        //     link_->writeString(msg);
        //     LoggingService::instance().info("[ControllerCommsMgr] TX: " + msg);
        // }

        // 2) Read any incoming lines from Teensy
        std::string line;
        // readLine may produce multiple lines if there was a burst
        while (link_->readLine(line)) {
            handleIncomingLine(line);
        }

        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }

    LoggingService::instance().info("[ControllerCommsMgr] Leaving runLoop()");
    link_->close();
}
		

