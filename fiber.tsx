import type { Element } from "ziran";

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
}

export interface CanvasProps {
  children?: unknown;
  /** Default camera settings; position defaults to [0, 0, 5]. */
  camera?: CameraProps;
  /** Use an orthographic default camera sized to the canvas in pixels. */
  orthographic?: boolean;
  /** Disable ACES Filmic tone mapping. */
  flat?: boolean;
  /** Disable sRGB color management and output encoding. */
  linear?: boolean;
  id?: string;
  className?: string;
  style?: string;
  /** Monotonic milliseconds for animation, like useFrame. */
  onFrame?: (time: number) => boolean | void;
}

export function Canvas(props: CanvasProps): Element {
  return (
    <threeCanvas
      id={props.id}
      className={props.className}
      style={props.style}
      camera={props.camera}
      orthographic={props.orthographic}
      flat={props.flat}
      linear={props.linear}
      onFrame={props.onFrame}
    >
      {props.children}
    </threeCanvas>
  );
}
