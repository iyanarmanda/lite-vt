<script lang="ts">
  import type { TrackingState } from '$lib/types/camera.interface';

  interface PoseOffset {
    yaw: number;
    pitch: number;
    roll: number;
  }

  interface Props {
    tracking: TrackingState | null;
    poseOffset: PoseOffset;
  }

  let { tracking, poseOffset }: Props = $props();
</script>

<div style="display: flex; flex-direction: column; gap: 10px; padding: 16px; border: 1px solid #cbd5e1; border-radius: 8px;">
  <h3 style="margin: 0 0 6px 0; font-size: 16px;">Parameter Tracking Real-Time</h3>

  {#if tracking}
    <div>
      Model Status:
      <strong>{tracking.tracker_ready ? 'Ready' : 'Failed'}</strong> |
      Face:
      <strong style="color: {tracking.face_detected ? 'seagreen' : 'crimson'};">
        {tracking.face_detected ? 'Detected' : 'Not detected'}
      </strong>
    </div>

    <div>Yaw (turn): <strong>{(tracking.yaw - poseOffset.yaw).toFixed(1)}°</strong></div>
    <div>Pitch (nod): <strong>{(tracking.pitch - poseOffset.pitch).toFixed(1)}°</strong></div>
    <div>Roll (tilt): <strong>{(tracking.roll - poseOffset.roll).toFixed(1)}°</strong></div>

    <label>
      Left eye ({(tracking.left_eye_open * 100).toFixed(0)}%)
      <progress value={tracking.left_eye_open} max="1" style="width: 100%;"></progress>
    </label>

    <label>
      Right eye ({(tracking.right_eye_open * 100).toFixed(0)}%)
      <progress value={tracking.right_eye_open} max="1" style="width: 100%;"></progress>
    </label>

    <label>
      Mouth open ({(tracking.mouth_open * 100).toFixed(0)}%)
      <progress value={tracking.mouth_open} max="1" style="width: 100%;"></progress>
    </label>

    <label>
      Smile ({(tracking.mouth_smile * 100).toFixed(0)}%)
      <progress value={tracking.mouth_smile} max="1" style="width: 100%;"></progress>
    </label>

    <label>
      Eyebrow up ({(tracking.brow_raise * 100).toFixed(0)}%)
      <progress value={tracking.brow_raise} max="1" style="width: 100%;"></progress>
    </label>
  {:else}
    <p style="color: #64748b; margin: 0;">Waiting for camera stream...</p>
  {/if}
</div>
