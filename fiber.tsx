import type { Element } from "ziran";
import type { ClickEvent, PointerEvent, WheelEvent } from "ziran/ui";

/*
 * react-three-fiber for Tao. Children use the same lowercase three.js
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
  id?: string;
  className?: string;
  style?: string | (() => string);
  /** Monotonic milliseconds for animation, like useFrame. */
  onFrame?: (time: number) => boolean | void;
  /** Canvas events after 3D objects had their turn, as on the R3F wrapper. */
  onClick?: (event: ClickEvent) => boolean | void;
  onPointerDown?: (event: PointerEvent) => void;
  onPointerMove?: (event: PointerEvent) => boolean | void;
  onPointerUp?: (event: PointerEvent) => void;
  onPointerCancel?: (event: PointerEvent) => void;
  onPointerLeave?: (event: PointerEvent) => boolean | void;
  onWheel?: (event: WheelEvent) => boolean | void;
}

export function Canvas(props: CanvasProps): Element {
  return (
    <threeCanvas
      id={props.id}
      className={props.className}
      style={typeof props.style === "function" ? props.style() : props.style}
      camera={typeof props.camera === "function" ? props.camera() : props.camera}
      orthographic={props.orthographic}
      flat={props.flat}
      linear={props.linear}
      onFrame={props.onFrame}
      onClick={props.onClick}
      onPointerDown={props.onPointerDown}
      onPointerMove={props.onPointerMove}
      onPointerUp={props.onPointerUp}
      onPointerCancel={props.onPointerCancel}
      onPointerLeave={props.onPointerLeave}
      onWheel={props.onWheel}
    >
      {props.children}
    </threeCanvas>
  );
}
