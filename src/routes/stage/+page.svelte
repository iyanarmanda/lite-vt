<script lang="ts">
  import { page } from '$app/state';
  import { invoke } from '@tauri-apps/api/core';
  import { listen } from '@tauri-apps/api/event';
  import AvatarCanvas from '$lib/components/AvatarStage.svelte';
  import type { CameraStats, TrackingState } from '$lib/types/camera.interface';

  interface StageSyncPayload {
    tracking: TrackingState | null;
    mirror: boolean;
    offset: { yaw: number; pitch: number; roll: number };
  }

  let tracking = $state<TrackingState | null>(null);
  let mirror = $state(true);
  let offset = $state({ yaw: 0, pitch: 0, roll: 0 });

  const bgMode = $derived(page.url.searchParams.get('bg'));
  const backgroundStyle = $derived(
    bgMode === 'green' ? '#00ff00' : bgMode === 'blue' ? '#0000ff' : 'transparent'
  );

  $effect(() => {
    let unlisten: (() => void) | undefined;
    let active = true;

    listen<StageSyncPayload>('vt-stage-sync', (event) => {
      tracking = event.payload.tracking;
      mirror = event.payload.mirror;
      offset = event.payload.offset;
    }).then((fn) => {
      if (active) unlisten = fn;
      else fn();
    });

    // Polling langsung agar tracking di OBS tidak ter-throttle saat window utama tidak fokus
    const timer = setInterval(async () => {
      try {
        const stats = await invoke<CameraStats>('get_camera_stats');
        if (stats.is_running) {
          tracking = await invoke<TrackingState>('get_tracking_state');
        } else {
          tracking = null;
        }
      } catch {
        // Abaikan jika backend belum siap
      }
    }, 16);

    return () => {
      active = false;
      unlisten?.();
      clearInterval(timer);
    };
  });
</script>

<svelte:head>
  <title>LiteVT Output</title>
</svelte:head>

<main
  data-tauri-drag-region
  style="position: relative; margin: 0; padding: 0; width: 100vw; height: 100vh; overflow: hidden; background: {backgroundStyle}; display: grid; place-items: center;"
>
  <AvatarCanvas {tracking} {mirror} {offset} frameless />
</main>

<style>
  :global(html, body) {
    margin: 0;
    padding: 0;
    background: transparent !important;
    overflow: hidden;
  }
</style>
