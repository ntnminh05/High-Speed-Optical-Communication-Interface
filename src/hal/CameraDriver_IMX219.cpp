#include "hal/CameraDriver_IMX219.h"
#include "services/LoggingService.h"

#include <stdexcept>

CameraDriver_IMX219::CameraDriver_IMX219() {
    static bool gstInitialized = false;
    if (!gstInitialized) {
        int argc = 0;
        char** argv = nullptr;
        gst_init(&argc, &argv);
        gstInitialized = true;
        LoggingService::instance().info("[CameraDriver_IMX219] GStreamer initialized.");
    }
}

CameraDriver_IMX219::~CameraDriver_IMX219() {
    stop();
    cleanupPipeline();
}

bool CameraDriver_IMX219::init(const std::string& device,
                               int width,
                               int height,
                               int fps)
{
    device_ = device;
    width_ = width;
    height_ = height;
    fps_ = fps;

    LoggingService::instance().info(
        "[CameraDriver_IMX219] init(): device=" + device_ +
        ", " + std::to_string(width_) + "x" + std::to_string(height_) +
        " @" + std::to_string(fps_) + "fps"
    );

    if (!buildPipeline()) {
        LoggingService::instance().error("[CameraDriver_IMX219] Failed to build GStreamer pipeline");
        return false;
    }

    initialized_ = true;
    return true;
}

bool CameraDriver_IMX219::buildPipeline() {
    cleanupPipeline();

    // Pipeline similar to your script, but using appsink:
    // nvarguscamerasrc sensor-id=0 !
    //   video/x-raw(memory:NVMM),width=...,height=...,framerate=fps/1 !
    //   nvvidconv ! video/x-raw,format=RGB ! appsink

    std::string pipelineDesc =
        "nvarguscamerasrc sensor-id=0 ! "
        "video/x-raw(memory:NVMM),width=" + std::to_string(width_) +
        ",height=" + std::to_string(height_) +
        ",framerate=" + std::to_string(fps_) + "/1 ! "
        "nvvidconv ! video/x-raw,format=RGB ! "
        "appsink name=mysink max-buffers=1 drop=true sync=false";

    GError* error = nullptr;
    pipeline_ = gst_parse_launch(pipelineDesc.c_str(), &error);
    if (!pipeline_) {
        std::string msg = "[CameraDriver_IMX219] gst_parse_launch failed: ";
        if (error && error->message) msg += error->message;
        LoggingService::instance().error(msg);
        if (error) g_error_free(error);
        return false;
    }

    // Find appsink
    appsink_ = gst_bin_get_by_name(GST_BIN(pipeline_), "mysink");
    if (!appsink_) {
        LoggingService::instance().error("[CameraDriver_IMX219] Failed to get appsink element");
        return false;
    }

    LoggingService::instance().info("[CameraDriver_IMX219] GStreamer pipeline built.");
    return true;
}

void CameraDriver_IMX219::cleanupPipeline() {
    if (appsink_) {
        gst_object_unref(appsink_);
        appsink_ = nullptr;
    }
    if (pipeline_) {
        gst_object_unref(pipeline_);
        pipeline_ = nullptr;
    }
}

bool CameraDriver_IMX219::start() {
    if (!initialized_ || !pipeline_) {
        LoggingService::instance().error("[CameraDriver_IMX219] start() called before init()");
        return false;
    }

    GstStateChangeReturn ret = gst_element_set_state(pipeline_, GST_STATE_PLAYING);
    if (ret == GST_STATE_CHANGE_FAILURE) {
        LoggingService::instance().error("[CameraDriver_IMX219] Failed to set pipeline to PLAYING");
        return false;
    }

    started_ = true;
    LoggingService::instance().info("[CameraDriver_IMX219] Pipeline set to PLAYING.");
    return true;
}

void CameraDriver_IMX219::stop() {
    if (pipeline_) {
        gst_element_set_state(pipeline_, GST_STATE_NULL);
        LoggingService::instance().info("[CameraDriver_IMX219] Pipeline set to NULL.");
    }
    started_ = false;
}

bool CameraDriver_IMX219::captureFrame(CameraFrame& frame) {
    if (!started_ || !appsink_) {
        LoggingService::instance().warn("[CameraDriver_IMX219] captureFrame() called while not started/appsink null");
        return false;
    }

    // Pull sample from appsink (non-blocking or blocking with timeout)
    GstSample* sample = nullptr;
    g_signal_emit_by_name(appsink_, "pull-sample", &sample, nullptr);

    if (!sample) {
        LoggingService::instance().warn("[CameraDriver_IMX219] No sample available from appsink");
        return false;
    }

    GstBuffer* buffer = gst_sample_get_buffer(sample);
    GstCaps* caps = gst_sample_get_caps(sample);
    if (!buffer || !caps) {
        LoggingService::instance().warn("[CameraDriver_IMX219] Invalid sample (no buffer/caps)");
        gst_sample_unref(sample);
        return false;
    }

    // Get width / height from caps
    GstStructure* s = gst_caps_get_structure(caps, 0);
    int width = 0, height = 0;
    gst_structure_get_int(s, "width", &width);
    gst_structure_get_int(s, "height", &height);

    GstMapInfo map;
    if (!gst_buffer_map(buffer, &map, GST_MAP_READ)) {
        LoggingService::instance().warn("[CameraDriver_IMX219] Failed to map buffer");
        gst_sample_unref(sample);
        return false;
    }

    frame.width = width;
    frame.height = height;
    frame.channels = 3; // RGB
    frame.data.assign(map.data, map.data + map.size);

    gst_buffer_unmap(buffer, &map);
    gst_sample_unref(sample);

    LoggingService::instance().info(
        "[CameraDriver_IMX219] Captured frame " +
        std::to_string(width) + "x" + std::to_string(height) +
        " (" + std::to_string(frame.data.size()) + " bytes)"
    );

    return true;
}

