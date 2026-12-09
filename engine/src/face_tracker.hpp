#pragma once

#include "one_euro_filter.hpp"
#include "vtuber_core.h"

#include <atomic>
#include <mutex>
#include <opencv2/face.hpp>
#include <opencv2/objdetect.hpp>
#include <opencv2/opencv.hpp>
#include <string>

class FaceTracker {
public:
    bool init(const std::string& yunet_path, const std::string& lbf_path);
    void process_frame(cv::Mat& frame, double dt_seconds, bool draw_overlay);
    TrackingState snapshot() const;

private:
    void reset_filters();

    mutable std::mutex mtx_;
    cv::Ptr<cv::FaceDetectorYN> detector_;
    cv::Ptr<cv::face::Facemark> facemark_;
    bool ready_ = false;
    TrackingState state_{};

    OneEuroFilter f_yaw_{1.5, 0.05};
    OneEuroFilter f_pitch_{1.5, 0.05};
    OneEuroFilter f_roll_{1.5, 0.05};
    OneEuroFilter f_left_eye_{2.5, 0.15};
    OneEuroFilter f_right_eye_{2.5, 0.15};
    OneEuroFilter f_mouth_open_{2.5, 0.15};
    OneEuroFilter f_mouth_smile_{1.5, 0.05};
    OneEuroFilter f_brow_{1.5, 0.05};
};

FaceTracker& global_tracker();
bool is_debug_overlay_enabled();
