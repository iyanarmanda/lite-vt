#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int index;
    char path[64];
    char name[64];
    int is_droidcam;
} CameraInfo;

typedef struct {
    int is_running;
    int device_index;
    int width;
    int height;
    double fps;
    uint64_t frame_count;
} CameraStats;

typedef struct {
    int tracker_ready;
    int face_detected;
    double yaw;            // Degree (-45 .. +45)
    double pitch;          // Degree (-35 .. +35)
    double roll;           // Degree (-45 .. +45)
    double left_eye_open;  // 0.0 (close) .. 1.0 (open)
    double right_eye_open; // 0.0 (close) .. 1.0 (open)
    double mouth_open;     // 0.0 (close) .. 1.0 (open widely)
    double mouth_smile;    // 0.0 (neutral) .. 1.0 (smile)
    double brow_raise;     // 0.0 (neutral) .. 1.0 (lifted)
    double track_ms;       // inferention duration per frame (ms)
} TrackingState;

// Discovery (V4L2)
int find_droidcam_index();
int list_video_devices(CameraInfo* out_cameras, int max_count);

// Capture Lifecycle
int start_camera(int index);
void stop_camera();
void get_camera_stats(CameraStats* out_stats);
int copy_latest_frame_jpeg(uint8_t* out_buf, int max_bytes, int quality);

// Face & Expression Tracking
int init_face_tracker(const char* yunet_model_path, const char* lbf_model_path);
void set_debug_overlay(int enabled);
void get_tracking_state(TrackingState* out_state);

#ifdef __cplusplus
}
#endif
