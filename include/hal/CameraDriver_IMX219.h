#pragma once

#include "interfaces/ICamera.h"
#include <string>
#include <gst/gst.h>

class CameraDriver_IMX219 : public ICamera {
public:
    CameraDriver_IMX219();
    ~CameraDriver_IMX219() override;

    bool init(const std::string& device,
              int width,
              int height,
              int fps) override;

    bool start() override;
    void stop() override;

    bool captureFrame(CameraFrame& frame) override;
    //bool started_ = false;

private:
    bool initialized_ = false;
 

    std::string device_;
    int width_ = 0;
    int height_ = 0;
    int fps_ = 0;

    GstElement* pipeline_ = nullptr;
    GstElement* appsink_ = nullptr;

    bool buildPipeline();
    void cleanupPipeline();
};

