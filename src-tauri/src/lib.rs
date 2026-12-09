mod ffi;

use serde::Serialize;
use std::ffi::{CStr, CString};
use std::path::PathBuf;
use tauri::RunEvent;

#[derive(Serialize)]
pub struct CameraDto {
    pub index: i32,
    pub path: String,
    pub name: String,
    pub is_droidcam: bool,
}

#[derive(Serialize)]
pub struct CameraStatsDto {
    pub is_running: bool,
    pub device_index: i32,
    pub width: i32,
    pub height: i32,
    pub fps: f64,
    pub frame_count: u64,
}

#[derive(Serialize)]
pub struct TrackingStateDto {
    pub tracker_ready: bool,
    pub face_detected: bool,
    pub yaw: f64,
    pub pitch: f64,
    pub roll: f64,
    pub left_eye_open: f64,
    pub right_eye_open: f64,
    pub mouth_open: f64,
    pub mouth_smile: f64,
    pub brow_raise: f64,
    pub track_ms: f64,
}

fn initialize_models() {
    let models_dir = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../engine/models");
    let yunet = models_dir.join("face_detection_yunet_2023mar.onnx");
    let lbf = models_dir.join("lbfmodel.yaml");

    if let (Ok(c_yunet), Ok(c_lbf)) = (
        CString::new(yunet.to_string_lossy().as_ref()),
        CString::new(lbf.to_string_lossy().as_ref()),
    ) {
        let ok = unsafe { ffi::init_face_tracker(c_yunet.as_ptr(), c_lbf.as_ptr()) };
        if ok != 1 {
            eprintln!("Failed to load face tracker model from {:?}", models_dir);
        }
    }
}

#[tauri::command]
fn scan_cameras() -> Vec<CameraDto> {
    let mut buffer: Vec<ffi::CameraInfo> = Vec::with_capacity(16);
    let count = unsafe {
        let n = ffi::list_video_devices(buffer.as_mut_ptr(), 16);
        buffer.set_len(n.max(0) as usize);
        n
    };

    buffer
        .into_iter()
        .take(count.max(0) as usize)
        .map(|c| unsafe {
            CameraDto {
                index: c.index,
                path: CStr::from_ptr(c.path.as_ptr()).to_string_lossy().into_owned(),
                name: CStr::from_ptr(c.name.as_ptr()).to_string_lossy().into_owned(),
                is_droidcam: c.is_droidcam == 1,
            }
        })
        .collect()
}

#[tauri::command]
fn start_droidcam() -> Result<i32, String> {
    let idx = unsafe { ffi::find_droidcam_index() };
    if idx < 0 {
        return Err("DroidCam not detected at /dev/video*.".into());
    }

    let ok = unsafe { ffi::start_camera(idx) };
    if ok == 1 {
        Ok(idx)
    } else {
        Err(format!("Failed to open V4L2 stream at /dev/video{}", idx))
    }
}

#[tauri::command]
fn start_camera_by_index(index: i32) -> Result<(), String> {
    let ok = unsafe { ffi::start_camera(index) };
    if ok == 1 {
        Ok(())
    } else {
        Err(format!("Failed to open /dev/video{}", index))
    }
}

#[tauri::command]
fn stop_camera_stream() {
    unsafe { ffi::stop_camera() };
}

#[tauri::command]
fn get_camera_stats() -> CameraStatsDto {
    let mut stats = ffi::CameraStats::default();
    unsafe { ffi::get_camera_stats(&mut stats) };

    CameraStatsDto {
        is_running: stats.is_running == 1,
        device_index: stats.device_index,
        width: stats.width,
        height: stats.height,
        fps: stats.fps,
        frame_count: stats.frame_count,
    }
}

#[tauri::command]
fn get_preview_frame() -> Result<Vec<u8>, String> {
    // Alokasi 1 MB untuk buffer JPEG preview
    let mut buf = vec![0u8; 1024 * 1024];
    let written = unsafe {
        ffi::copy_latest_frame_jpeg(buf.as_mut_ptr(), buf.len() as i32, 75)
    };

    if written > 0 {
        buf.truncate(written as usize);
        Ok(buf)
    } else if written == 0 {
        Err("No frame yet".into())
    } else {
        Err("Frame size exceeds the preview buffer capacity".into())
    }
}

#[tauri::command]
fn get_tracking_state() -> TrackingStateDto {
    let mut state = ffi::TrackingState::default();
    unsafe { ffi::get_tracking_state(&mut state) };

    TrackingStateDto {
        tracker_ready: state.tracker_ready == 1,
        face_detected: state.face_detected == 1,
        yaw: state.yaw,
        pitch: state.pitch,
        roll: state.roll,
        left_eye_open: state.left_eye_open,
        right_eye_open: state.right_eye_open,
        mouth_open: state.mouth_open,
        mouth_smile: state.mouth_smile,
        brow_raise: state.brow_raise,
        track_ms: state.track_ms,
    }
}

#[tauri::command]
fn toggle_debug_overlay(enabled: bool) {
    unsafe { ffi::set_debug_overlay(if enabled { 1 } else { 0 }) };
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .setup(|_app| {
            initialize_models();
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            scan_cameras,
            start_droidcam,
            start_camera_by_index,
            stop_camera_stream,
            get_camera_stats,
            get_preview_frame,
            get_tracking_state,
            toggle_debug_overlay,
        ])
        .build(tauri::generate_context!())
        .expect("error while building tauri application")
        .run(|_app_handle, event| {
            if let RunEvent::Exit = event {
                unsafe { ffi::stop_camera() };
            }
        });
}
