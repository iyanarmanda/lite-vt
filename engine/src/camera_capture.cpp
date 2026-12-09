#include "face_tracker.hpp"
#include "vtuber_core.h"

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <opencv2/opencv.hpp>
#include <thread>
#include <vector>

namespace {

std::mutex g_lifecycle_mtx;
std::mutex g_frame_mtx;
std::thread g_capture_thread;

std::atomic<bool> g_running{false};
std::atomic<int> g_device_index{-1};
std::atomic<int> g_width{0};
std::atomic<int> g_height{0};
std::atomic<double> g_fps{0.0};
std::atomic<uint64_t> g_frame_count{0};

cv::Mat g_latest_frame;

void stop_camera_internal() {
    g_running.store(false);
    if (g_capture_thread.joinable()) {
        g_capture_thread.join();
    }
    g_device_index.store(-1);
    g_width.store(0);
    g_height.store(0);
    g_fps.store(0.0);

    std::lock_guard<std::mutex> lock(g_frame_mtx);
    g_latest_frame.release();
}

void capture_loop(cv::VideoCapture cap) {
    using clock = std::chrono::steady_clock;
    auto window_start = clock::now();
    auto prev_frame_time = window_start;
    int frames_in_window = 0;

    cv::Mat frame;
    while (g_running.load()) {
        if (!cap.read(frame) || frame.empty()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }

        auto now = clock::now();
        double dt = std::chrono::duration<double>(now - prev_frame_time).count();
        prev_frame_time = now;

        // Jalankan face & expression tracking
        global_tracker().process_frame(frame, dt, is_debug_overlay_enabled());

        g_width.store(frame.cols);
        g_height.store(frame.rows);
        g_frame_count.fetch_add(1);

        {
            std::lock_guard<std::mutex> lock(g_frame_mtx);
            frame.copyTo(g_latest_frame);
        }

        frames_in_window++;
        double elapsed = std::chrono::duration<double>(now - window_start).count();
        if (elapsed >= 1.0) {
            g_fps.store(frames_in_window / elapsed);
            frames_in_window = 0;
            window_start = now;
        }
    }

    cap.release();
}

} // namespace

extern "C" {

int start_camera(int index) {
    std::lock_guard<std::mutex> lock(g_lifecycle_mtx);

    if (g_running.load()) {
        stop_camera_internal();
    }

    cv::VideoCapture cap(index, cv::CAP_V4L2);
    if (!cap.isOpened()) {
        return 0;
    }

    cap.set(cv::CAP_PROP_BUFFERSIZE, 1);

    g_device_index.store(index);
    g_frame_count.store(0);
    g_fps.store(0.0);
    g_running.store(true);

    g_capture_thread = std::thread(capture_loop, std::move(cap));
    return 1;
}

void stop_camera() {
    std::lock_guard<std::mutex> lock(g_lifecycle_mtx);
    stop_camera_internal();
}

void get_camera_stats(CameraStats* out_stats) {
    if (!out_stats) return;
    out_stats->is_running = g_running.load() ? 1 : 0;
    out_stats->device_index = g_device_index.load();
    out_stats->width = g_width.load();
    out_stats->height = g_height.load();
    out_stats->fps = g_fps.load();
    out_stats->frame_count = g_frame_count.load();
}

int copy_latest_frame_jpeg(uint8_t* out_buf, int max_bytes, int quality) {
    if (!out_buf || max_bytes <= 0) return 0;

    cv::Mat snapshot;
    {
        std::lock_guard<std::mutex> lock(g_frame_mtx);
        if (g_latest_frame.empty()) return 0;
        snapshot = g_latest_frame.clone();
    }

    std::vector<uint8_t> encoded;
    std::vector<int> params = {cv::IMWRITE_JPEG_QUALITY, quality};
    if (!cv::imencode(".jpg", snapshot, encoded, params)) {
        return 0;
    }

    if (static_cast<int>(encoded.size()) > max_bytes) {
        return -1;
    }

    std::memcpy(out_buf, encoded.data(), encoded.size());
    return static_cast<int>(encoded.size());
}

} // extern "C"
