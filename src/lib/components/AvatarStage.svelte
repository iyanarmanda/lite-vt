<script lang="ts">
  import { untrack } from 'svelte';
  import {
    ensureCubismFramework,
    Live2DModelController
  } from '$lib/live2d/Live2DModelController';
  import type { TrackingState } from '$lib/types/camera.interface';

  interface Props {
    tracking: TrackingState | null;
    modelUrl?: string;
    mirror?: boolean;
    offset?: { yaw: number; pitch: number; roll: number };
    frameless?: boolean;
    paused?: boolean;
  }

  let {
    tracking,
    modelUrl = '/models/ren_en/runtime/ren.model3.json',
    mirror = true,
    offset = { yaw: 0, pitch: 0, roll: 0 },
    frameless = false,
    paused = false
  }: Props = $props();

  let canvasEl: HTMLCanvasElement | undefined = $state();
  let statusText = $state('Loading Ren model...');
  let loadError = $state<string | null>(null);
  let mirrorMotion = $state(untrack(() => mirror));
  let zoom = $state(1.5);
  let offsetY = $state(-0.35);

  $effect(() => {
    mirrorMotion = mirror;
  });

  $effect(() => {
    const displayCanvas = canvasEl;
    const currentModelUrl = modelUrl;
    if (!displayCanvas) return;

    const ctx2d = displayCanvas.getContext('2d', { willReadFrequently: true });
    if (!ctx2d) {
      loadError = 'Canvas 2D context tidak tersedia.';
      return;
    }

    const glCanvas = document.createElement('canvas');
    const contextAttrs: WebGLContextAttributes = {
      alpha: true,
      premultipliedAlpha: true,
      antialias: false,
      stencil: true,
      preserveDrawingBuffer: true
    };

    const gl =
      glCanvas.getContext('webgl2', contextAttrs) ||
      glCanvas.getContext('webgl', contextAttrs);

    if (!gl) {
      loadError = 'WebGL not registered in this WebView.';
      return;
    }

    let controller: Live2DModelController | null = null;
    let animId = 0;
    let disposed = false;

    const syncCanvasSize = () => {
      // Kunci DPR = 1 agar beban gl.readPixels tetap ringan di iGPU Vega
      const w = Math.max(1, Math.floor(displayCanvas.clientWidth));
      const h = Math.max(1, Math.floor(displayCanvas.clientHeight));
      if (displayCanvas.width !== w || displayCanvas.height !== h) {
        displayCanvas.width = w;
        displayCanvas.height = h;
      }
      if (glCanvas.width !== w || glCanvas.height !== h) {
        glCanvas.width = w;
        glCanvas.height = h;
      }
    };

    const resizeObserver = new ResizeObserver(syncCanvasSize);
    resizeObserver.observe(displayCanvas);
    syncCanvasSize();

    let rawPixels: Uint8Array | null = null;
    let rawPixels32: Uint32Array | null = null;
    let imgData: ImageData | null = null;
    let dst32: Uint32Array | null = null;

    const blitViaReadPixels = () => {
      const w = glCanvas.width;
      const h = glCanvas.height;
      const byteLen = w * h * 4;

      if (!rawPixels || rawPixels.length !== byteLen) {
        rawPixels = new Uint8Array(byteLen);
        rawPixels32 = new Uint32Array(rawPixels.buffer);
      }
      if (!imgData || imgData.width !== w || imgData.height !== h) {
        imgData = ctx2d.createImageData(w, h);
        dst32 = new Uint32Array(imgData.data.buffer);
      }

      gl.readPixels(0, 0, w, h, gl.RGBA, gl.UNSIGNED_BYTE, rawPixels);

      const src = rawPixels;
      const src32 = rawPixels32!;
      const dst = imgData.data;
      const out32 = dst32!;

      for (let y = 0; y < h; y++) {
        const srcRowPx = (h - 1 - y) * w;
        const dstRowPx = y * w;

        for (let x = 0; x < w; x++) {
          const sIdx = srcRowPx + x;
          const dIdx = dstRowPx + x;
          const px = src32[sIdx];
          const a = px >>> 24;

          if (a === 0) {
            out32[dIdx] = 0;
          } else if (a === 255) {
            out32[dIdx] = px;
          } else {
            const bIdx = sIdx * 4;
            const oIdx = dIdx * 4;
            const invA = 255 / a;
            dst[oIdx] = Math.min(255, (src[bIdx] * invA + 0.5) | 0);
            dst[oIdx + 1] = Math.min(255, (src[bIdx + 1] * invA + 0.5) | 0);
            dst[oIdx + 2] = Math.min(255, (src[bIdx + 2] * invA + 0.5) | 0);
            dst[oIdx + 3] = a;
          }
        }
      }

      ctx2d.putImageData(imgData, 0, 0);
    };

    (async () => {
      try {
        ensureCubismFramework();
        const instance = new Live2DModelController();
        await instance.loadFromModelJson(currentModelUrl, gl);

        if (disposed) {
          instance.dispose();
          return;
        }

        controller = instance;
        statusText = 'Ren (Live2D Cubism 5.3) — Active';
        loadError = null;

        let lastTime = performance.now();
        const startTime = lastTime;
        let frameCount = 0;
        let useReadPixelsFallback = false;
        const targetFrameMs = 1000 / 30;

        const renderLoop = (now: number) => {
          if (disposed) return;

          if (untrack(() => paused)) {
            lastTime = performance.now();
            setTimeout(() => {
              if (!disposed) animId = requestAnimationFrame(renderLoop);
            }, 250);
            return;
          }

          animId = requestAnimationFrame(renderLoop);

          const elapsedFrameMs = now - lastTime;
          if (elapsedFrameMs < targetFrameMs - 1) return;

          const deltaSec = Math.min(elapsedFrameMs / 1000, 0.1);
          const elapsedSec = (now - startTime) / 1000;
          lastTime = now;

          const rawTracking = untrack(() => tracking);
          const currentOffset = untrack(() => offset);
          const latestTracking = rawTracking
            ? {
                ...rawTracking,
                yaw: rawTracking.yaw - currentOffset.yaw,
                pitch: rawTracking.pitch - currentOffset.pitch,
                roll: rawTracking.roll - currentOffset.roll
              }
            : null;

          const latestMirror = untrack(() => mirrorMotion);
          const latestZoom = untrack(() => zoom);
          const latestOffsetY = untrack(() => offsetY);

          gl.viewport(0, 0, glCanvas.width, glCanvas.height);
          gl.clearColor(0.0, 0.0, 0.0, 0.0);
          gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);

          controller?.updateAndDraw(deltaSec, elapsedSec, latestTracking, {
            mirror: latestMirror,
            zoom: latestZoom,
            offsetY: latestOffsetY
          });

          if (!useReadPixelsFallback) {
            ctx2d.clearRect(0, 0, displayCanvas.width, displayCanvas.height);
            ctx2d.drawImage(glCanvas, 0, 0);

            if (frameCount === 5) {
              const check = ctx2d.getImageData(
                0,
                0,
                displayCanvas.width,
                displayCanvas.height
              ).data;
              let hasPixels = false;
              for (let i = 3; i < check.length; i += 64) {
                if (check[i] > 0) {
                  hasPixels = true;
                  break;
                }
              }
              if (!hasPixels) {
                useReadPixelsFallback = true;
                blitViaReadPixels();
                statusText = 'Ren (Live2D Cubism 5.3) — Active (Software Blit)';
              }
            }
          } else {
            blitViaReadPixels();
          }

          frameCount++;
        };

        animId = requestAnimationFrame(renderLoop);
      } catch (err) {
        loadError = String(err);
        statusText = 'Failed to load model';
      }
    })();

    return () => {
      disposed = true;
      cancelAnimationFrame(animId);
      resizeObserver.disconnect();
      controller?.dispose();
    };
  });
</script>

<div
  style={frameless
    ? 'width: 100%; height: 100%; display: grid; place-items: center; background: transparent;'
    : 'border: 1px solid #334155; border-radius: 8px; overflow: hidden; background: #0f172a; color: #f1f1f1;'}
>
  {#if !frameless}
    <div style="display: flex; justify-content: space-between; align-items: center; gap: 8px; margin-bottom: 8px;">
      <div>
        <strong>Avatar Preview (2D Live2D)</strong>
        <div style="font-size: 12px; color: #aaa;">{statusText}</div>
      </div>

      <label style="font-size: 13px; display: flex; align-items: center; gap: 4px;">
        <input type="checkbox" bind:checked={mirrorMotion} />
        Mirror
      </label>
    </div>

    <div style="display: grid; grid-template-columns: 1fr 1fr; gap: 10px; margin-bottom: 8px; font-size: 12px; color: #ccc;">
      <label>
        Zoom ({zoom.toFixed(2)}x)
        <input type="range" min="0.4" max="3.0" step="0.05" bind:value={zoom} style="width: 100%;" />
      </label>
      <label>
        Y position ({offsetY.toFixed(2)})
        <input type="range" min="-1.5" max="1.5" step="0.02" bind:value={offsetY} style="width: 100%;" />
      </label>
    </div>

    {#if loadError}
      <p style="color: #ff6b6b; font-size: 13px; margin: 4px 0;">{loadError}</p>
    {/if}
  {/if}

  <canvas
    bind:this={canvasEl}
    style={frameless
      ? 'width: 100%; height: 100%; object-fit: contain; display: block; background: transparent;'
      : 'width: 100%; aspect-ratio: 16 / 9; display: block;'}
  ></canvas>
</div>
