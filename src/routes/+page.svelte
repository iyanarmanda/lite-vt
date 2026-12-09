<script lang="ts">
  import { invoke } from '@tauri-apps/api/core';
  import { emit } from '@tauri-apps/api/event';
  import { WebviewWindow } from '@tauri-apps/api/webviewWindow';
  import AvatarCanvas from '$lib/components/AvatarStage.svelte';
  import CameraFeed from '$lib/components/CameraFeed.svelte';
  import TrackingParameters from '$lib/components/TrackingParameters.svelte';
  import type { CameraInfo, CameraStats, TrackingState } from '$lib/types/camera.interface';

  let cameras = $state<CameraInfo[]>([]);
  let stats = $state<CameraStats | null>(null);
  let tracking = $state<TrackingState | null>(null);
  let mirrorAvatar = $state(true);
  let poseOffset = $state({ yaw: 0, pitch: 0, roll: 0 });
  let error = $state<string | null>(null);
  let obsWindowOpen = $state(false);
  let isPageHidden = $state(false);

  async function syncStageConfig() {
    await emit('vt-stage-sync', {
      tracking,
      mirror: mirrorAvatar,
      offset: poseOffset
    });
  }

  $effect(() => {
    mirrorAvatar;
    poseOffset;
    syncStageConfig();
  });

  async function openObsWindow(useChromaKey = false) {
    error = null;
    const url = useChromaKey ? '/stage?bg=green' : '/stage';

    const existing = await WebviewWindow.getByLabel('obs-output');
    if (existing) {
      obsWindowOpen = true;
      await existing.setFocus();
      await syncStageConfig();
      return;
    }

    const obsWin = new WebviewWindow('obs-output', {
      url,
      title: 'LiteVT Otput',
      width: 720,
      height: 720,
      decorations: false,
      transparent: !useChromaKey,
      resizable: true
    });

    obsWin.once('tauri://created', () => {
      obsWindowOpen = true;
      syncStageConfig();
    });

    obsWin.once('tauri://destroyed', () => {
      obsWindowOpen = false;
    });

    obsWin.once('tauri://error', (e) => {
      error = `Gagal membuka window OBS: ${JSON.stringify(e.payload)}`;
    });
  }

  async function handleScan() {
    error = null;
    cameras = await invoke<CameraInfo[]>('scan_cameras');
  }

  async function handleStartByIndex(index: number) {
    error = null;
    try {
      await invoke('start_camera_by_index', { index });
    } catch (err) {
      error = String(err);
    }
  }

  async function handleStop() {
    await invoke('stop_camera_stream');
    stats = null;
    tracking = null;
  }

  async function calibrateNeutralPose() {
    if (!tracking?.face_detected) return;
    poseOffset = {
      yaw: tracking.yaw,
      pitch: tracking.pitch,
      roll: tracking.roll
    };
  }

  $effect(() => {
    handleScan();

    const onVisibility = () => {
      isPageHidden = document.hidden;
    };
    document.addEventListener('visibilitychange', onVisibility);

    const timer = setInterval(async () => {
      if (document.hidden) return;

      const currentStats = await invoke<CameraStats>('get_camera_stats');
      stats = currentStats;

      if (currentStats.is_running) {
        tracking = await invoke<TrackingState>('get_tracking_state');
      }
    }, 33);

    return () => {
      document.removeEventListener('visibilitychange', onVisibility);
      clearInterval(timer);
    };
  });
</script>

<main style="padding: 20px; font-family: sans-serif; max-width: 1120px; margin: 0 auto;">
  <h2 style="margin-top: 0;">LiteVT</h2>

  <div style="display: flex; flex-wrap: wrap; gap: 8px; align-items: center; margin-bottom: 16px;">
    <button onclick={handleScan}>Scan /dev/video*</button>
    <button onclick={handleStop}>Stop</button>
    <button onclick={calibrateNeutralPose} disabled={!tracking?.face_detected}>
      Neutral Position Calibration
    </button>

    <span style="border-left: 1px solid #cbd5e1; height: 20px; margin: 0 4px;"></span>

    <button onclick={() => openObsWindow(false)}>
      OBS Output (Transparent)
    </button>
    <button onclick={() => openObsWindow(true)}>
      OBS Output (Green Screen)
    </button>
  </div>

  {#if error}
    <p style="color: crimson;">{error}</p>
  {/if}

  {#if !stats?.is_running}
    <ul>
      {#each cameras as cam (cam.index)}
        <li style="margin-bottom: 6px;">
          <strong>{cam.path}</strong> — {cam.name}
          <button style="margin-left: 8px;" onclick={() => handleStartByIndex(cam.index)}>
            Use
          </button>
        </li>
      {/each}
    </ul>
  {/if}

  <div style="display: grid; grid-template-columns: minmax(420px, 560px) 1fr; gap: 24px; align-items: start;">
    <div style="display: flex; flex-direction: column; gap: 14px;">
      <CameraFeed {stats} {tracking} bind:mirror={mirrorAvatar} />

      <AvatarCanvas
        {tracking}
        mirror={mirrorAvatar}
        offset={poseOffset}
        paused={obsWindowOpen || isPageHidden}
      />
    </div>

    <TrackingParameters {tracking} {poseOffset} />
  </div>
</main>
