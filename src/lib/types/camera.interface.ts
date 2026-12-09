export interface CameraInfo {
  index: number;
  path: string;
  name: string;
  is_droidcam: boolean;
}

export interface CameraStats {
  is_running: boolean;
  device_index: number;
  width: number;
  height: number;
  fps: number;
  frame_count: number;
}

export interface TrackingState {
  tracker_ready: boolean;
  face_detected: boolean;
  yaw: number;
  pitch: number;
  roll: number;
  left_eye_open: number;
  right_eye_open: number;
  mouth_open: number;
  mouth_smile: number;
  brow_raise: number;
  track_ms: number;
}
