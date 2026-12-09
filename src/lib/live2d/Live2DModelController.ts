import { Live2DCubismFramework as live2dcubismframework } from './framework/live2dcubismframework';
import { CubismUserModel } from './framework/model/cubismusermodel';
import { CubismModelSettingJson } from './framework/cubismmodelsettingjson';
import type { ICubismModelSetting } from './framework/icubismmodelsetting';
import { CubismDefaultParameterId } from './framework/cubismdefaultparameterid';
import { CubismRenderer_WebGL } from './framework/rendering/cubismrenderer_webgl';
import { CubismShaderManager_WebGL } from './framework/rendering/cubismshader_webgl';
import { CubismMatrix44 } from './framework/math/cubismmatrix44';
import type { CubismIdHandle } from './framework/id/cubismid';
import type { TrackingState } from '$lib/types/camera';

const CubismFramework = live2dcubismframework.CubismFramework;
const LogLevel = live2dcubismframework.LogLevel;

let frameworkInitialized = false;

export function ensureCubismFramework(): void {
  if (frameworkInitialized) return;

  if (typeof (window as unknown as { Live2DCubismCore?: unknown }).Live2DCubismCore === 'undefined') {
    throw new Error(
      'Live2DCubismCore belum dimuat. Pastikan /live2d/live2dcubismcore.min.js ada di static/live2d/ dan dimuat di src/app.html.'
    );
  }

  if (!CubismFramework.isStarted()) {
    const option: live2dcubismframework.Option = {
      logFunction: (msg: string) => console.debug('[Live2D]', msg),
      loggingLevel: LogLevel?.LogLevel_Warning ?? 3
    };
    CubismFramework.startUp(option);
  }

  CubismFramework.initialize();
  frameworkInitialized = true;
}

export class Live2DModelController extends CubismUserModel {
  private setting: ICubismModelSetting | null = null;
  private textures: WebGLTexture[] = [];
  private gl: WebGLRenderingContext | WebGL2RenderingContext | null = null;
  private ready = false;

  private idAngleX!: CubismIdHandle;
  private idAngleY!: CubismIdHandle;
  private idAngleZ!: CubismIdHandle;
  private idBodyAngleX!: CubismIdHandle;
  private idBodyAngleZ!: CubismIdHandle;
  private idEyeLOpen!: CubismIdHandle;
  private idEyeROpen!: CubismIdHandle;
  private idEyeBallX!: CubismIdHandle;
  private idEyeBallY!: CubismIdHandle;
  private idBrowLY!: CubismIdHandle;
  private idBrowRY!: CubismIdHandle;
  private idMouthOpenY!: CubismIdHandle;
  private idMouthForm!: CubismIdHandle;
  private idBreath!: CubismIdHandle;

  private curYaw = 0;
  private curPitch = 0;
  private curRoll = 0;
  private curEyeL = 1;
  private curEyeR = 1;
  private curMouthOpen = 0;
  private curMouthForm = 0;
  private curBrow = 0;

  constructor() {
    super();
    const idMgr = CubismFramework.getIdManager();
    this.idAngleX = idMgr.getId(CubismDefaultParameterId.ParamAngleX);
    this.idAngleY = idMgr.getId(CubismDefaultParameterId.ParamAngleY);
    this.idAngleZ = idMgr.getId(CubismDefaultParameterId.ParamAngleZ);
    this.idBodyAngleX = idMgr.getId(CubismDefaultParameterId.ParamBodyAngleX);
    this.idBodyAngleZ = idMgr.getId(CubismDefaultParameterId.ParamBodyAngleZ);
    this.idEyeLOpen = idMgr.getId(CubismDefaultParameterId.ParamEyeLOpen);
    this.idEyeROpen = idMgr.getId(CubismDefaultParameterId.ParamEyeROpen);
    this.idEyeBallX = idMgr.getId(CubismDefaultParameterId.ParamEyeBallX);
    this.idEyeBallY = idMgr.getId(CubismDefaultParameterId.ParamEyeBallY);
    this.idBrowLY = idMgr.getId(CubismDefaultParameterId.ParamBrowLY);
    this.idBrowRY = idMgr.getId(CubismDefaultParameterId.ParamBrowRY);
    this.idMouthOpenY = idMgr.getId(CubismDefaultParameterId.ParamMouthOpenY);
    this.idMouthForm = idMgr.getId(CubismDefaultParameterId.ParamMouthForm);
    this.idBreath = idMgr.getId(CubismDefaultParameterId.ParamBreath);
  }

  private verifyFramebufferSupport(
    gl: WebGLRenderingContext | WebGL2RenderingContext
  ): void {
    if (gl.isContextLost()) {
      throw new Error(
        'WebGL context lost in WebKitGTK'
      );
    }

    const prevFbo = gl.getParameter(gl.FRAMEBUFFER_BINDING);
    const prevTex = gl.getParameter(gl.TEXTURE_BINDING_2D);

    const tex = gl.createTexture();
    const fbo = gl.createFramebuffer();
    if (!tex || !fbo) {
      throw new Error('Failed to allocate WebGLTexture / WebGLFramebuffer.');
    }

    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, 256, 256, 0, gl.RGBA, gl.UNSIGNED_BYTE, null);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);

    gl.bindFramebuffer(gl.FRAMEBUFFER, fbo);
    gl.framebufferTexture2D(gl.FRAMEBUFFER, gl.COLOR_ATTACHMENT0, gl.TEXTURE_2D, tex, 0);

    const status = gl.checkFramebufferStatus(gl.FRAMEBUFFER);
    const glErr = gl.getError();

    gl.bindFramebuffer(gl.FRAMEBUFFER, prevFbo);
    gl.bindTexture(gl.TEXTURE_2D, prevTex);
    gl.deleteFramebuffer(fbo);
    gl.deleteTexture(tex);

    if (status !== gl.FRAMEBUFFER_COMPLETE) {
      const version = gl.getParameter(gl.VERSION);
      const renderer = gl.getParameter(gl.RENDERER);
      throw new Error(
        `FBO incomplete (status=0x${status.toString(16)}, err=0x${glErr.toString(16)}, ${version}, ${renderer}).`
      );
    }
  }

  private installDrawDiagnostics(
    gl: WebGLRenderingContext | WebGL2RenderingContext
  ): void {
    const origDrawElements = gl.drawElements.bind(gl);
    let logged = false;

    gl.drawElements = ((
      mode: GLenum,
      count: GLsizei,
      type: GLenum,
      offset: GLintptr
    ): void => {
      origDrawElements(mode, count, type, offset);
      if (logged) return;

      const err = gl.getError();
      if (err === gl.NO_ERROR) return;

      const prog = gl.getParameter(gl.CURRENT_PROGRAM) as WebGLProgram | null;
      if (!prog) return;
      logged = true;

      const fbo = gl.getParameter(gl.FRAMEBUFFER_BINDING);
      const numAttribs = gl.getProgramParameter(prog, gl.ACTIVE_ATTRIBUTES) as number;

      const details: string[] = [];
      for (let i = 0; i < numAttribs; i++) {
        const info = gl.getActiveAttrib(prog, i);
        if (!info) continue;
        const loc = gl.getAttribLocation(prog, info.name);
        const enabled =
          loc >= 0 ? gl.getVertexAttrib(loc, gl.VERTEX_ATTRIB_ARRAY_ENABLED) : false;
        const arrType =
          loc >= 0 ? gl.getVertexAttrib(loc, gl.VERTEX_ATTRIB_ARRAY_TYPE) : 0;
        const isInt =
          'VERTEX_ATTRIB_ARRAY_INTEGER' in gl && loc >= 0
            ? gl.getVertexAttrib(
                loc,
                (gl as WebGL2RenderingContext).VERTEX_ATTRIB_ARRAY_INTEGER
              )
            : false;
        const hasBuf =
          loc >= 0
            ? Boolean(gl.getVertexAttrib(loc, gl.VERTEX_ATTRIB_ARRAY_BUFFER_BINDING))
            : false;

        details.push(
          `${info.name}@${loc}(shader=0x${info.type.toString(16)}, en=${enabled}, type=0x${Number(arrType).toString(16)}, int=${isInt}, buf=${hasBuf})`
        );
      }

      console.error(
        `[Live2D DrawError] err=0x${err.toString(16)} defaultFBO=${fbo === null} | ${details.join(' ; ')}`
      );
    }) as typeof gl.drawElements;
  }

  private async waitForShadersReady(
    renderer: CubismRenderer_WebGL,
    gl: WebGLRenderingContext | WebGL2RenderingContext
  ): Promise<void> {
    renderer.loadShaders();
    const shader = CubismShaderManager_WebGL.getInstance().getShader(gl);
    const deadline = performance.now() + 3000;

    while (!shader._isShaderLoaded) {
      if (performance.now() > deadline) {
        throw new Error('Timeout. waiting for shader Live2D compilation.');
      }
      await new Promise((r) => setTimeout(r, 15));
    }
  }
  
  public async loadFromModelJson(
    modelJsonUrl: string,
    gl: WebGLRenderingContext | WebGL2RenderingContext
  ): Promise<void> {
    this.gl = gl;
    this.ready = false;

    const lastSlash = modelJsonUrl.lastIndexOf('/');
    const baseDir = lastSlash >= 0 ? modelJsonUrl.substring(0, lastSlash + 1) : '';

    const settingRes = await fetch(modelJsonUrl);
    if (!settingRes.ok) {
      throw new Error(`Failed to read ${modelJsonUrl} (HTTP ${settingRes.status})`);
    }
    const settingBuf = await settingRes.arrayBuffer();
    this.setting = new CubismModelSettingJson(settingBuf, settingBuf.byteLength);

    const mocFile = this.setting.getModelFileName();
    if (!mocFile) {
      throw new Error('ModelFileName not found on .model3.json');
    }
    const mocBuf = await this.fetchArrayBuffer(baseDir + mocFile);
    this.loadModel(mocBuf);

    const physicsFile = this.setting.getPhysicsFileName();
    if (physicsFile) {
      const physicsBuf = await this.fetchArrayBuffer(baseDir + physicsFile);
      this.loadPhysics(physicsBuf, physicsBuf.byteLength);
    }

    const poseFile = this.setting.getPoseFileName();
    if (poseFile) {
      const poseBuf = await this.fetchArrayBuffer(baseDir + poseFile);
      this.loadPose(poseBuf, poseBuf.byteLength);
    }

    const userDataFile = this.setting.getUserDataFile?.();
    if (userDataFile) {
      const userDataBuf = await this.fetchArrayBuffer(baseDir + userDataFile);
      this.loadUserData(userDataBuf, userDataBuf.byteLength);
    }

    const model = this.getModel();
    if (!model) {
      throw new Error(
        `Model failed to iniate from ${mocFile}. Make sure live2dcubismcore.min.js support Cubism 5.3.`
      );
    }

    this.verifyFramebufferSupport(gl);
    this.installDrawDiagnostics(gl);

    const renderW = Math.max(1204, gl.drawingBufferWidth);
    const renderH = Math.max(1204, gl.drawingBufferHeight);

    this.createRenderer(renderW, renderH, 1);

    const renderer = this.getRenderer<CubismRenderer_WebGL>();
    renderer.startUp(gl);
    renderer.setIsPremultipliedAlpha(true);

    await this.waitForShadersReady(renderer, gl);

    const texCount = this.setting.getTextureCount();
    for (let i = 0; i < texCount; i++) {
      const texFile = this.setting.getTextureFileName(i);
      if (!texFile) continue;
      const tex = await this.createWebGLTexture(gl, baseDir + texFile);
      this.textures.push(tex);
      renderer.bindTexture(i, tex);
    }

    this.ready = true;
  }

  public updateAndDraw(
    deltaSec: number,
    elapsedSec: number,
    tracking: TrackingState | null,
    options: { mirror: boolean; zoom: number; offsetY: number }
  ): void {
    const model = this.getModel();
    if (!this.ready || !model || !this.gl) return;

    const paramCount = model.getParameterCount();
    for (let i = 0; i < paramCount; i++) {
      model.setParameterValueByIndex(i, model.getParameterDefaultValue(i));
    }

    const sign = options.mirror ? -1 : 1;
    const lerp = (a: number, b: number, t: number) => a + (b - a) * t;
    const clamp = (v: number, min: number, max: number) => Math.max(min, Math.min(max, v));

    if (tracking && tracking.face_detected) {
      const targetYaw = clamp(tracking.yaw * sign * 1.15, -30, 30);
      const targetPitch = clamp(-tracking.pitch * 1.15, -30, 30);
      const targetRoll = clamp(tracking.roll * sign * 1.1, -30, 30);

      const targetEyeL = clamp(
        options.mirror ? tracking.right_eye_open : tracking.left_eye_open,
        0,
        1
      );
      const targetEyeR = clamp(
        options.mirror ? tracking.left_eye_open : tracking.right_eye_open,
        0,
        1
      );
      const targetMouthOpen = clamp(tracking.mouth_open * 1.15, 0, 1);
      const targetMouthForm = clamp(tracking.mouth_smile * 1.2 - 0.15, -1, 1);
      const targetBrow = clamp((tracking.brow_raise - 0.35) * 2.2, -1, 1);

      this.curYaw = lerp(this.curYaw, targetYaw, 0.45);
      this.curPitch = lerp(this.curPitch, targetPitch, 0.45);
      this.curRoll = lerp(this.curRoll, targetRoll, 0.45);
      this.curEyeL = lerp(this.curEyeL, targetEyeL, 0.65);
      this.curEyeR = lerp(this.curEyeR, targetEyeR, 0.65);
      this.curMouthOpen = lerp(this.curMouthOpen, targetMouthOpen, 0.65);
      this.curMouthForm = lerp(this.curMouthForm, targetMouthForm, 0.4);
      this.curBrow = lerp(this.curBrow, targetBrow, 0.4);
    } else {
      this.curYaw = lerp(this.curYaw, 0, 0.08);
      this.curPitch = lerp(this.curPitch, 0, 0.08);
      this.curRoll = lerp(this.curRoll, 0, 0.08);
      this.curEyeL = lerp(this.curEyeL, 1, 0.15);
      this.curEyeR = lerp(this.curEyeR, 1, 0.15);
      this.curMouthOpen = lerp(this.curMouthOpen, 0, 0.15);
      this.curMouthForm = lerp(this.curMouthForm, 0, 0.08);
      this.curBrow = lerp(this.curBrow, 0, 0.08);
    }

    model.setParameterValueById(this.idAngleX, this.curYaw);
    model.setParameterValueById(this.idAngleY, this.curPitch);
    model.setParameterValueById(this.idAngleZ, this.curRoll);
    model.setParameterValueById(this.idBodyAngleX, this.curYaw * 0.3);
    model.setParameterValueById(this.idBodyAngleZ, this.curRoll * 0.25);

    model.setParameterValueById(this.idEyeLOpen, this.curEyeL);
    model.setParameterValueById(this.idEyeROpen, this.curEyeR);
    model.setParameterValueById(this.idEyeBallX, clamp(this.curYaw / 35, -1, 1));
    model.setParameterValueById(this.idEyeBallY, clamp(this.curPitch / 35, -1, 1));
    model.setParameterValueById(this.idBrowLY, this.curBrow);
    model.setParameterValueById(this.idBrowRY, this.curBrow);

    model.setParameterValueById(this.idMouthOpenY, this.curMouthOpen);
    model.setParameterValueById(this.idMouthForm, this.curMouthForm);

    const breathVal = (Math.sin(elapsedSec * 2.4) + 1.0) * 0.5;
    model.setParameterValueById(this.idBreath, breathVal);

    if (this._physics) {
      this._physics.evaluate(model, deltaSec);
    }

    if (this._pose) {
      this._pose.updateParameters(model, deltaSec);
    }

    model.update();

    const canvas = this.gl.canvas as HTMLCanvasElement;
    const projection = new CubismMatrix44();
    const aspect = canvas.width / Math.max(1, canvas.height);

    if (aspect > 1) {
      projection.scale(1.0 / aspect, 1.0);
    } else {
      projection.scale(1.0, aspect);
    }

    projection.scaleRelative(options.zoom, options.zoom);
    projection.translateRelative(0, options.offsetY);

    const modelMatrix = this.getModelMatrix?.();
    if (modelMatrix) {
      const m = modelMatrix.getArray();
      if (Number.isFinite(m[0]) && m[0] !== 0 && Number.isFinite(m[5]) && m[5] !== 0) {
        projection.multiplyByMatrix(modelMatrix);
      }
    }

    this.gl.disable(this.gl.CULL_FACE);
    this.gl.disable(this.gl.DEPTH_TEST);
    this.gl.colorMask(true, true, true, true);

    const renderer = this.getRenderer<CubismRenderer_WebGL>();
    renderer.setMvpMatrix(projection);

    const framebuffer = this.gl.getParameter(this.gl.FRAMEBUFFER_BINDING);
    const viewport = [0, 0, canvas.width, canvas.height];
    renderer.setRenderState(framebuffer, viewport);
    if ('createVertexArray' in this.gl) {
      const gl2 = this.gl as WebGL2RenderingContext;
      const vao = gl2.createVertexArray();
      gl2.bindVertexArray(vao);
      renderer.drawModel();
      gl2.bindVertexArray(null);
      gl2.deleteVertexArray(vao);
    } else {
      renderer.drawModel();
    }
  }

  public dispose(): void {
    if (this.gl) {
      for (const tex of this.textures) {
        this.gl.deleteTexture(tex);
      }
    }
    this.textures = [];
    this.release();
  }

  public inspectRenderOutput(): string {
    const model = this.getModel();
    if (!model || !this.gl) return 'model/gl null';

    const w = this.gl.drawingBufferWidth;
    const h = this.gl.drawingBufferHeight;
    const pixels = new Uint8Array(w * h * 4);
    this.gl.readPixels(0, 0, w, h, this.gl.RGBA, this.gl.UNSIGNED_BYTE, pixels);

    let nonBg = 0;
    let sampleRgba = 'none';
    const r0 = pixels[0];
    const g0 = pixels[1];
    const b0 = pixels[2];
    const a0 = pixels[3];

    for (let i = 0; i < pixels.length; i += 16) {
      if (
        pixels[i] !== r0 ||
        pixels[i + 1] !== g0 ||
        pixels[i + 2] !== b0 ||
        pixels[i + 3] !== a0
      ) {
        nonBg++;
        if (nonBg === 500) {
          sampleRgba = `[${pixels[i]},${pixels[i + 1]},${pixels[i + 2]},${pixels[i + 3]}]`;
        }
      }
    }

    const summary = `drawables=${model.getDrawableCount()}, nonBg=${nonBg}, bg=[${r0},${g0},${b0},${a0}], fg=${sampleRgba}`;
    console.info('[Live2D Inspect]', summary);
    return summary;
  }

  private async fetchArrayBuffer(url: string): Promise<ArrayBuffer> {
    const res = await fetch(url);
    if (!res.ok) {
      throw new Error(`Gagal memuat aset ${url} (HTTP ${res.status})`);
    }
    return res.arrayBuffer();
  }

  private createWebGLTexture(
    gl: WebGLRenderingContext,
    url: string
  ): Promise<WebGLTexture> {
    return new Promise((resolve, reject) => {
      const img = new Image();
      img.onload = () => {
        const tex = gl.createTexture();
        if (!tex) {
          reject(new Error('Failed to create WebGLTexture'));
          return;
        }
        gl.bindTexture(gl.TEXTURE_2D, tex);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
        gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
        gl.pixelStorei(gl.UNPACK_PREMULTIPLY_ALPHA_WEBGL, 1);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, img);
        gl.generateMipmap(gl.TEXTURE_2D);
        gl.bindTexture(gl.TEXTURE_2D, null);
        resolve(tex);
      };
      img.onerror = () => reject(new Error(`Failed to load texture ${url}`));
      img.src = url;
    });
  }
}
