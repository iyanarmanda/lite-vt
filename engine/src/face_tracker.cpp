#include "face_tracker.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

namespace {

std::atomic<bool> g_debug_overlay{true};
constexpr int kDetectMaxWidth = 320;

struct PoseStabilizerState {
    bool has_box = false;
    double bx = 0.0;
    double by = 0.0;
    double bw = 0.0;
    double bh = 0.0;

    cv::Size last_det_size{0, 0};
    std::vector<cv::Point2f> smooth_lm;

    bool has_pose = false;
    cv::Mat rvec;
    cv::Mat tvec;
    double last_yaw = 0.0;
    double last_pitch = 0.0;
    double last_roll = 0.0;

    void reset() {
        has_box = false;
        last_det_size = cv::Size(0, 0);
        smooth_lm.clear();
        has_pose = false;
        rvec.release();
        tvec.release();
        last_yaw = 0.0;
        last_pitch = 0.0;
        last_roll = 0.0;
    }
};

PoseStabilizerState g_stab;

double clamp_val(double v, double lo, double hi) {
    return std::max(lo, std::min(hi, v));
}

double clamp01(double v) {
    return clamp_val(v, 0.0, 1.0);
}

double normalize_range(double val, double min_val, double max_val) {
    if (max_val <= min_val) return 0.0;
    return clamp01((val - min_val) / (max_val - min_val));
}

double dist2d(const cv::Point2f& a, const cv::Point2f& b) {
    return cv::norm(a - b);
}

double compute_ear(const std::vector<cv::Point2f>& lm, int start_idx) {
    double v1 = dist2d(lm[start_idx + 1], lm[start_idx + 5]);
    double v2 = dist2d(lm[start_idx + 2], lm[start_idx + 4]);
    double h = dist2d(lm[start_idx + 0], lm[start_idx + 3]);
    return (h > 1e-5) ? (v1 + v2) / (2.0 * h) : 0.0;
}

} // namespace

FaceTracker& global_tracker() {
    static FaceTracker instance;
    return instance;
}

bool is_debug_overlay_enabled() {
    return g_debug_overlay.load();
}

void FaceTracker::reset_filters() {
    g_stab.reset();
    f_yaw_.reset();
    f_pitch_.reset();
    f_roll_.reset();
    f_left_eye_.reset();
    f_right_eye_.reset();
    f_mouth_open_.reset();
    f_mouth_smile_.reset();
    f_brow_.reset();
}

bool FaceTracker::init(const std::string& yunet_path, const std::string& lbf_path) {
    std::lock_guard<std::mutex> lock(mtx_);
    try {
        cv::setNumThreads(2);

        detector_ = cv::FaceDetectorYN::create(
            yunet_path, "", cv::Size(320, 240), 0.7f, 0.3f, 5000
        );
        facemark_ = cv::face::FacemarkLBF::create();
        facemark_->loadModel(lbf_path);

        ready_ = (!detector_.empty() && !facemark_.empty());
        state_.tracker_ready = ready_ ? 1 : 0;
        reset_filters();
        return ready_;
    } catch (...) {
        ready_ = false;
        state_.tracker_ready = 0;
        return false;
    }
}

void FaceTracker::process_frame(cv::Mat& frame, double dt_seconds, bool draw_overlay) {
    auto t_start = std::chrono::steady_clock::now();

    std::lock_guard<std::mutex> lock(mtx_);
    if (!ready_ || frame.empty()) return;

    const double safe_dt = clamp_val(dt_seconds, 1.0 / 120.0, 0.1);

    cv::Mat detect_frame;
    double det_scale = 1.0;
    if (frame.cols > kDetectMaxWidth) {
        det_scale = static_cast<double>(kDetectMaxWidth) / static_cast<double>(frame.cols);
        int det_h = std::max(1, static_cast<int>(std::lround(frame.rows * det_scale)));
        cv::resize(frame, detect_frame, cv::Size(kDetectMaxWidth, det_h), 0, 0, cv::INTER_LINEAR);
    } else {
        detect_frame = frame;
    }

    if (g_stab.last_det_size != detect_frame.size()) {
        detector_->setInputSize(detect_frame.size());
        g_stab.last_det_size = detect_frame.size();
    }

    cv::Mat faces;
    detector_->detect(detect_frame, faces);

    if (faces.rows <= 0) {
        state_.face_detected = 0;
        g_stab.has_box = false;
        g_stab.has_pose = false;
        return;
    }

    int best_row = 0;
    float best_area = 0.0f;
    for (int i = 0; i < faces.rows; ++i) {
        float w = faces.at<float>(i, 2);
        float h = faces.at<float>(i, 3);
        if (w * h > best_area) {
            best_area = w * h;
            best_row = i;
        }
    }

    const double inv_scale = 1.0 / det_scale;
    double raw_bx = static_cast<double>(faces.at<float>(best_row, 0)) * inv_scale;
    double raw_by = static_cast<double>(faces.at<float>(best_row, 1)) * inv_scale;
    double raw_bw = static_cast<double>(faces.at<float>(best_row, 2)) * inv_scale;
    double raw_bh = static_cast<double>(faces.at<float>(best_row, 3)) * inv_scale;

    if (!g_stab.has_box || std::abs(raw_bx - g_stab.bx) > raw_bw * 0.35 ||
        std::abs(raw_by - g_stab.by) > raw_bh * 0.35) {
        g_stab.bx = raw_bx;
        g_stab.by = raw_by;
        g_stab.bw = raw_bw;
        g_stab.bh = raw_bh;
        g_stab.has_box = true;
    } else {
        const double box_alpha = 0.30;
        g_stab.bx += box_alpha * (raw_bx - g_stab.bx);
        g_stab.by += box_alpha * (raw_by - g_stab.by);
        g_stab.bw += box_alpha * (raw_bw - g_stab.bw);
        g_stab.bh += box_alpha * (raw_bh - g_stab.bh);
    }

    int x = std::max(0, static_cast<int>(std::lround(g_stab.bx)));
    int y = std::max(0, static_cast<int>(std::lround(g_stab.by)));
    int w = std::min(frame.cols - x, static_cast<int>(std::lround(g_stab.bw)));
    int h = std::min(frame.rows - y, static_cast<int>(std::lround(g_stab.bh)));

    if (w <= 10 || h <= 10) {
        state_.face_detected = 0;
        g_stab.has_pose = false;
        return;
    }

    std::vector<cv::Rect> rects = {cv::Rect(x, y, w, h)};
    std::vector<std::vector<cv::Point2f>> landmarks;

    if (!facemark_->fit(frame, rects, landmarks) || landmarks.empty() || landmarks[0].size() < 68) {
        state_.face_detected = 0;
        g_stab.has_pose = false;
        return;
    }

    const auto& raw_lm = landmarks[0];

    if (g_stab.smooth_lm.size() != raw_lm.size()) {
        g_stab.smooth_lm = raw_lm;
    } else {
        const double scale_ref = std::max(15.0, dist2d(raw_lm[36], raw_lm[45]));
        for (size_t i = 0; i < raw_lm.size(); ++i) {
            double norm_move = dist2d(raw_lm[i], g_stab.smooth_lm[i]) / scale_ref;
            double t = clamp01((norm_move - 0.005) / 0.035);
            double alpha = 0.12 + t * 0.78;
            g_stab.smooth_lm[i].x += static_cast<float>(alpha * (raw_lm[i].x - g_stab.smooth_lm[i].x));
            g_stab.smooth_lm[i].y += static_cast<float>(alpha * (raw_lm[i].y - g_stab.smooth_lm[i].y));
        }
    }

    const auto& lm = g_stab.smooth_lm;

    double raw_right_eye = normalize_range(compute_ear(raw_lm, 36), 0.17, 0.31);
    double raw_left_eye  = normalize_range(compute_ear(raw_lm, 42), 0.17, 0.31);

    double mouth_v = (dist2d(raw_lm[61], raw_lm[67]) + dist2d(raw_lm[62], raw_lm[66]) + dist2d(raw_lm[63], raw_lm[65])) / 3.0;
    double mouth_h = dist2d(raw_lm[60], raw_lm[64]);
    double raw_mouth_open = normalize_range((mouth_h > 1e-5) ? (mouth_v / mouth_h) : 0.0, 0.06, 0.55);

    double inter_ocular = dist2d(lm[36], lm[45]);
    double outer_mouth_w = dist2d(lm[48], lm[54]);
    double raw_smile = normalize_range((inter_ocular > 1e-5) ? (outer_mouth_w / inter_ocular) : 0.0, 0.52, 0.72);

    double left_brow_dist  = dist2d(lm[24], (lm[43] + lm[44]) * 0.5f);
    double right_brow_dist = dist2d(lm[19], (lm[37] + lm[38]) * 0.5f);
    double avg_brow_ratio  = (inter_ocular > 1e-5) ? ((left_brow_dist + right_brow_dist) * 0.5 / inter_ocular) : 0.0;
    double raw_brow = normalize_range(avg_brow_ratio, 0.22, 0.34);

    static const std::vector<cv::Point3d> model_points = {
        {0.0, 0.0, 0.0},
        {0.0, 65.0, -15.0},
        {-43.0, -32.0, -26.0},
        {43.0, -32.0, -26.0},
        {-28.0, 28.0, -20.0},
        {28.0, 28.0, -20.0}
    };
    static const cv::Mat dist_coeffs = cv::Mat::zeros(4, 1, CV_64F);

    std::vector<cv::Point2d> image_points = {
        lm[30], lm[8], lm[36], lm[45], lm[48], lm[54]
    };

    double focal_length = static_cast<double>(frame.cols);
    cv::Point2d center(frame.cols / 2.0, frame.rows / 2.0);
    cv::Matx33d cam_matrix(
        focal_length, 0.0, center.x,
        0.0, focal_length, center.y,
        0.0, 0.0, 1.0
    );

    cv::Mat rvec, tvec;
    bool solved = false;
    if (g_stab.has_pose) {
        rvec = g_stab.rvec.clone();
        tvec = g_stab.tvec.clone();
        solved = cv::solvePnP(
            model_points, image_points, cam_matrix, dist_coeffs,
            rvec, tvec, true, cv::SOLVEPNP_ITERATIVE
        );
    } else {
        solved = cv::solvePnP(
            model_points, image_points, cam_matrix, dist_coeffs,
            rvec, tvec, false, cv::SOLVEPNP_EPNP
        );
        if (solved) {
            cv::solvePnP(
                model_points, image_points, cam_matrix, dist_coeffs,
                rvec, tvec, true, cv::SOLVEPNP_ITERATIVE
            );
        }
    }

    double raw_pitch = g_stab.last_pitch;
    double raw_yaw   = g_stab.last_yaw;
    double raw_roll  = g_stab.last_roll;

    if (solved && !rvec.empty() && !tvec.empty()) {
        double tz = tvec.at<double>(2);
        cv::Mat rmat;
        cv::Rodrigues(rvec, rmat);

        double sy = std::sqrt(rmat.at<double>(0, 0) * rmat.at<double>(0, 0) +
                              rmat.at<double>(1, 0) * rmat.at<double>(1, 0));
        if (sy > 1e-6 && tz > 80.0 && tz < 4000.0) {
            double cand_pitch = std::atan2(rmat.at<double>(2, 1), rmat.at<double>(2, 2)) * 180.0 / M_PI;
            double cand_yaw   = std::atan2(-rmat.at<double>(2, 0), sy) * 180.0 / M_PI;
            double cand_roll  = std::atan2(rmat.at<double>(1, 0), rmat.at<double>(0, 0)) * 180.0 / M_PI;

            bool within_bounds =
                std::abs(cand_yaw) <= 75.0 &&
                std::abs(cand_pitch) <= 65.0 &&
                std::abs(cand_roll) <= 75.0;

            bool no_spike = !g_stab.has_pose || (
                std::abs(cand_yaw - g_stab.last_yaw) < 35.0 &&
                std::abs(cand_pitch - g_stab.last_pitch) < 35.0 &&
                std::abs(cand_roll - g_stab.last_roll) < 35.0
            );

            if (within_bounds && no_spike) {
                raw_pitch = cand_pitch;
                raw_yaw   = cand_yaw;
                raw_roll  = cand_roll;

                g_stab.rvec = rvec.clone();
                g_stab.tvec = tvec.clone();
                g_stab.last_yaw = raw_yaw;
                g_stab.last_pitch = raw_pitch;
                g_stab.last_roll = raw_roll;
                g_stab.has_pose = true;
            } else {
                g_stab.has_pose = false;
            }
        } else {
            g_stab.has_pose = false;
        }
    }

    state_.face_detected  = 1;
    state_.yaw            = f_yaw_.filter(raw_yaw, safe_dt);
    state_.pitch          = f_pitch_.filter(raw_pitch, safe_dt);
    state_.roll           = f_roll_.filter(raw_roll, safe_dt);
    state_.left_eye_open  = f_left_eye_.filter(raw_left_eye, safe_dt);
    state_.right_eye_open = f_right_eye_.filter(raw_right_eye, safe_dt);
    state_.mouth_open     = f_mouth_open_.filter(raw_mouth_open, safe_dt);
    state_.mouth_smile    = f_mouth_smile_.filter(raw_smile, safe_dt);
    state_.brow_raise     = f_brow_.filter(raw_brow, safe_dt);

    if (draw_overlay) {
        cv::rectangle(frame, rects[0], cv::Scalar(0, 220, 120), 2);
        for (const auto& pt : lm) {
            cv::circle(frame, pt, 2, cv::Scalar(0, 255, 180), -1);
        }
        if (g_stab.has_pose && !g_stab.rvec.empty() && !g_stab.tvec.empty()) {
            cv::drawFrameAxes(frame, cam_matrix, dist_coeffs, g_stab.rvec, g_stab.tvec, 50.0f, 2);
        }
    }

    auto t_end = std::chrono::steady_clock::now();
    state_.track_ms = std::chrono::duration<double, std::milli>(t_end - t_start).count();
}

TrackingState FaceTracker::snapshot() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return state_;
}

extern "C" {

int init_face_tracker(const char* yunet_model_path, const char* lbf_model_path) {
    if (!yunet_model_path || !lbf_model_path) return 0;
    return global_tracker().init(yunet_model_path, lbf_model_path) ? 1 : 0;
}

void set_debug_overlay(int enabled) {
    g_debug_overlay.store(enabled != 0);
}

void get_tracking_state(TrackingState* out_state) {
    if (!out_state) return;
    *out_state = global_tracker().snapshot();
}

} // extern "C"
