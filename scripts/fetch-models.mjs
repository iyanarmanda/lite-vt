import { execFileSync } from 'node:child_process';
import {
  createWriteStream,
  existsSync,
  mkdirSync,
  renameSync,
  statSync,
  unlinkSync,
} from 'node:fs';
import { dirname, resolve } from 'node:path';
import { Readable } from 'node:stream';
import { pipeline } from 'node:stream/promises';

const LBF_MODEL_URL =
  process.env.LBF_MODEL_URL ||
  'https://github.com/iyanarmanda/lite-vt/releases/download/models-v1/lbfmodel.yaml';
const LBF_DEST_PATH = resolve('engine/models/lbfmodel.yaml');
const LBF_MIN_BYTES = 50 * 1024 * 1024;

const LIVE2D_MODEL_URL =
  process.env.LIVE2D_MODEL_URL ||
  'https://github.com/iyanarmanda/lite-vt/releases/download/models-v1/ren_en.tar.gz';
const LIVE2D_BASE_DIR = resolve('static/models');
const LIVE2D_CHECK_FILE = resolve('static/models/ren_en/runtime/ren.model3.json');
const LIVE2D_MIN_BYTES = 5 * 1024 * 1024;

async function downloadToTmp(url, tmpPath, minBytes, label) {
  mkdirSync(dirname(tmpPath), { recursive: true });
  console.log(`[models] Downloading ${label} from ${url}...`);

  const response = await fetch(url);
  if (!response.ok || !response.body) {
    throw new Error(`Failed to download ${label} (HTTP ${response.status} ${response.statusText})`);
  }

  await pipeline(Readable.fromWeb(response.body), createWriteStream(tmpPath));

  const { size } = statSync(tmpPath);
  if (size < minBytes) {
    throw new Error(`${label} file size not valid: (${size} bytes)`);
  }

  return size;
}

async function fetchLbfModel() {
  if (existsSync(LBF_DEST_PATH) && statSync(LBF_DEST_PATH).size >= LBF_MIN_BYTES) {
    console.log('[models] lbfmodel.yaml already exists, download skipped.');
    return;
  }

  const tmpPath = `${LBF_DEST_PATH}.tmp`;
  try {
    const size = await downloadToTmp(LBF_MODEL_URL, tmpPath, LBF_MIN_BYTES, 'lbfmodel.yaml');
    renameSync(tmpPath, LBF_DEST_PATH);
    console.log(`[models] saved at ${LBF_DEST_PATH} (${(size / 1024 / 1024).toFixed(2)} MB)`);
  } catch (error) {
    if (existsSync(tmpPath)) unlinkSync(tmpPath);
    throw error;
  }
}

async function fetchLive2dModel() {
  if (existsSync(LIVE2D_CHECK_FILE)) {
    console.log('[models] ren_en Live2D model already exists, download skipped.');
    return;
  }

  const tmpPath = resolve(LIVE2D_BASE_DIR, 'ren_en.tar.gz.tmp');
  try {
    const size = await downloadToTmp(
      LIVE2D_MODEL_URL,
      tmpPath,
      LIVE2D_MIN_BYTES,
      'ren_en.tar.gz',
    );
    execFileSync('tar', ['-xzf', tmpPath, '-C', LIVE2D_BASE_DIR]);

    if (!existsSync(LIVE2D_CHECK_FILE)) {
      throw new Error('Extraction completed, but ren.model3.json was not found.');
    }

    console.log(
      `[models] extracted ren_en at ${LIVE2D_BASE_DIR}/ren_en (${(size / 1024 / 1024).toFixed(2)} MB archive)`,
    );
  } finally {
    if (existsSync(tmpPath)) unlinkSync(tmpPath);
  }
}

Promise.all([fetchLbfModel(), fetchLive2dModel()]).catch((error) => {
  console.error(`[models] Error: ${error.message}`);
  process.exit(1);
});
