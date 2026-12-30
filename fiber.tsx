import { native } from "ziran";
import { zx_three_canvas, zx_three_use_frame } from "./canvas.c";
import type { Element, Resource } from "ziran";
import type { ClickEvent, PointerEvent, WheelEvent } from "ziran";

/*
 * react-three-fiber for Ziran. Children use the same lowercase three.js
 * elements as @react-three/fiber: mesh, group, planeGeometry,
 * meshStandardMaterial, ambientLight, perspectiveCamera and so on. Arrays
 * replace Vector3/Color instances, imported images replace loaded textures,
 * and onFrame replaces useFrame.
 */

export type Vector3 = [number, number, number];

export const FrontSide = 0;
export const BackSide = 1;
export const DoubleSide = 2;

export const NoBlending = 0;
export const NormalBlending = 1;
export const AdditiveBlending = 2;

export interface CameraProps {
  position?: Vector3;
  rotation?: Vector3;
  /** Points the default camera at this world position (default: origin). */
  lookAt?: Vector3;
  fov?: number;
  near?: number;
  far?: number;
  zoom?: number;
  /** PerspectiveCamera.view: a window into a larger frame, as setViewOffset. */
  view?: {
    fullWidth: number;
    fullHeight: number;
    offsetX: number;
    offsetY: number;
    width: number;
    height: number;
  };
}

export interface CanvasProps {
  children?: unknown;
  /** Wrapper element attributes, like the R3F div props. */
  id?: string;
  className?: string;
  /** React CSSProperties records are accepted beside CSS text. */
  style?: string | Record<string, string | number | undefined> | (() => string);
  /**
   * Default camera settings; position defaults to [0, 0, 5]. Pass a function
   * when the settings read signals, so updates move the camera.
   */
  camera?: CameraProps | (() => CameraProps);
  /** Use an orthographic default camera sized to the canvas in pixels. */
  orthographic?: boolean;
  /** Disable ACES Filmic tone mapping. */
  flat?: boolean;
  /** Disable sRGB color management and output encoding. */
  linear?: boolean;
  /** Positive render pixels per logical unit on native GLES. Omit for display scale. */
  dpr?: number;
  /**
   * Turn off the native 2×2 sample grid to render one sample per target pixel.
   * With `samples: 4` the GPU keeps four coverage samples per pixel and shades each
   * pixel once. Set `alphaToCoverage` on materials whose alpha cuts out a shape.
   */
  gl?: { antialias?: boolean; samples?: 0 | 4 };
  /**
   * Monotonic milliseconds for animation. Return { scene: true } to update
   * live 3D bindings without rebuilding surrounding UI; return true (or void)
   * when ordinary UI also changed, and false when nothing changed. Return
   * { nextFrame } with a monotonic deadline when the scene can wait.
   * Input and other callbacks can still wake it earlier.
   */
  onFrame?: (time: number) => boolean | void | { scene: true } | { nextFrame: number };
  /** Canvas events after 3D objects had their turn, as on the R3F wrapper. */
  onClick?: (event: ClickEvent) => boolean | void;
  onPointerDown?: (event: PointerEvent) => void;
  onPointerMove?: (event: PointerEvent) => boolean | void;
  onPointerUp?: (event: PointerEvent) => void;
  onPointerCancel?: (event: PointerEvent) => void;
  onPointerLeave?: (event: PointerEvent) => boolean | void;
  onWheel?: (event: WheelEvent) => boolean | void;
}

export const Canvas = zx_three_canvas as (props: CanvasProps) => Element;

/** Called every frame with the frame time, like the react-three-fiber hook. */
export const useFrame = zx_three_use_frame as (
  callback: (time: number) => void
) => void;

export type Quaternion = [number, number, number, number];
/** Rest-local XYZW rotations keyed by VRM humanoid roles or exact glTF node names. */
export type HumanoidPose = Record<string, Quaternion>;

export interface SkinnedModelProps {
  /** An embedded glTF/GLB/VRM resource, a byte string, or an array of bytes. */
  bytes: Resource | string | number[];
  /** Exact glTF mesh names omitted when constructing the scene. */
  hiddenMeshes?: string[];
  /** Missing bones retain their rest-local rotation. */
  pose?: HumanoidPose | (() => HumanoidPose);
  /** VRM blink weight from 0 (rest) to 1 (closed). */
  blink?: number | (() => number);
  /** Whole-model opacity from 0 to 1. Defaults to 1. */
  opacity?: number;
  position?: Vector3 | (() => Vector3);
  rotation?: Vector3 | (() => Vector3);
  scale?: number | Vector3 | (() => number | Vector3);
  visible?: boolean | (() => boolean);
}

export const SkinnedModel: (props: SkinnedModelProps) => Element =
  native("three.SkinnedModel");

/**
 * Whether `SkinnedModel` can show this file without reading it first. The first call
 * starts reading it beside the program, so a page with a large model stays responsive.
 */
export const modelReady: (bytes: Resource) => boolean = native("three.modelReady");
