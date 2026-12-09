use std::os::raw::{c_char, c_double, c_int};

#[repr(C)]
pub struct CameraInfo {
    pub index: c_int,
    pub path: [c_char; 64],
    pub name: [c_char; 64],
    pub is_droidcam: c_int,
}

#[repr(C)]
#[derive(Default)]
pub struct CameraStats {
    pub is_running: c_int,
    pub device_index: c_int,
    pub width: c_int,
    pub height: c_int,
    pub fps: c_double,
    pub frame_count: u64,
}

#[repr(C)]
#[derive(Default)]
pub struct TrackingState {
    pub tracker_ready: c_int,
    pub face_detected: c_int,
    pub yaw: c_double,
    pub pitch: c_double,
    pub roll: c_double,
    pub left_eye_open: c_double,
    pub right_eye_open: c_double,
    pub mouth_open: c_double,
    pub mouth_smile: c_double,
    pub brow_raise: c_double,
    pub track_ms: c_double,
}

unsafe extern "C" {
    pub fn find_droidcam_index() -> c_int;
    pub fn list_video_devices(out_cameras: *mut CameraInfo, max_count: c_int) -> c_int;
    pub fn start_camera(index: c_int) -> c_int;
    pub fn stop_camera();
    pub fn get_camera_stats(out_stats: *mut CameraStats);
    pub fn copy_latest_frame_jpeg(out_buf: *mut u8, max_bytes: c_int, quality: c_int) -> c_int;
    pub fn init_face_tracker(yunet_model_path: *const c_char, lbf_model_path: *const c_char) -> c_int;
    pub fn set_debug_overlay(enabled: c_int);
    pub fn get_tracking_state(out_state: *mut TrackingState);
}

