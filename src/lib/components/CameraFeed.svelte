<script lang="ts">
  import { invoke } from '@tauri-apps/api/core';
  import type { CameraStats, TrackingState } from '$lib/types/camera.interface';

  interface Props {
    stats: CameraStats | null;
    tracking: TrackingState | null;
    mirror?: boolean;
  }

  let { stats, tracking, mirror = $bindable(true) }: Props = $props();

  let showOverlay = $state(true);
  let previewUrl = $state<string | null>(null);

  let currentUrl: string | null = null;
  let staleUrl: string | null = null;

  const isRunning = $derived(Boolean(stats?.is_running));

  async function handleOverlayChange() {
    await invoke('toggle_debug_overlay', { enabled: showOverlay });
  }

  function handleImageLoad() {
    if (staleUrl) {
      URL.revokeObjectURL(staleUrl);
      staleUrl = null;
    }
  }

  function clearPreview() {
    if (staleUrl) {
      URL.revokeObjectURL(staleUrl);
      staleUrl = null;
    }
    if (currentUrl) {
      URL.revokeObjectURL(currentUrl);
      currentUrl = null;
    }
    previewUrl = null;
  }

  $effect(() => {
    if (!isRunning) {
      clearPreview();
      return;
    }

    let active = true;
    let timer: ReturnType<typeof setTimeout>;

    async function fetchFrame() {
      if (!active) return;

      if (!document.hidden) {
        try {
          const bytes = await invoke<number[]>('get_preview_frame');
          if (!active) return;

          const blob = new Blob([new Uint8Array(bytes)], { type: 'image/jpeg' });
          const nextUrl = URL.createObjectURL(blob);

          if (staleUrl) URL.revokeObjectURL(staleUrl);
          staleUrl = currentUrl;
          currentUrl = nextUrl;
          previewUrl = nextUrl;
        } catch { }
      }

      if (active) {
        timer = setTimeout(fetchFrame, 33);
      }
    }

    fetchFrame();

    return () => {
      active = false;
      clearTimeout(timer);
      clearPreview();
    };
  });
</script>

<div style="border: 1px solid #334155; border-radius: 8px; overflow: hidden; background: #0f172a;">
  <div
    style="padding: 8px 12px; background: #1e293b; color: #e2e8f0; font-size: 13px; display: flex; flex-wrap: wrap; justify-content: space-between; align-items: center; gap: 8px;"
  >
    <div>
      <strong>Camera Input</strong>
      {#if stats?.is_running}
        — {stats.width}x{stats.height} @ {stats.fps.toFixed(1)} FPS
        {#if tracking} | {tracking.track_ms.toFixed(1)} ms{/if}
      {:else}
        — Inactive
      {/if}
    </div>

    <div style="display: flex; align-items: center; gap: 10px; font-size: 12px;">
      <label style="display: flex; align-items: center; gap: 4px; cursor: pointer;">
        <input type="checkbox" bind:checked={showOverlay} onchange={handleOverlayChange} />
        Landmark Overlay
      </label>

      <label style="display: flex; align-items: center; gap: 4px; cursor: pointer;">
        <input type="checkbox" bind:checked={mirror} />
        Mirror
      </label>
    </div>
  </div>

  {#if isRunning && previewUrl}
    <img
      src={previewUrl}
      onload={handleImageLoad}
      alt="Camera Feed"
      style="width: 100%; aspect-ratio: 16 / 9; object-fit: cover; display: block; transform: {mirror ? 'scaleX(-1)' : 'none'};"
    />
  {:else}
    <div style="width: 100%; aspect-ratio: 16 / 9; display: grid; place-items: center; color: #94a3b8;">
      Start the camera
    </div>
  {/if}
</div>
