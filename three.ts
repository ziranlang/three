import { three_vector3 } from "./objects.c";

export interface Vector3 {
  x: number;
  y: number;
  z: number;
  set(x: number, y: number, z: number): Vector3;
  setScalar(value: number): Vector3;
}

export const Vector3 = function (...args: any[]) {
  return three_vector3(args[0], args[1], args[2]);
} as unknown as { new (x?: number, y?: number, z?: number): Vector3 };
import type { Element, ImageHandle, Resource } from "ziran";
import {
  three_group,
  three_scene,
  three_mesh,
  three_basic,
  three_standard,
  three_lambert,
  three_plane,
  three_box,
  three_sphere,
  three_circle,
  three_directional,
  three_ambient,
  three_hemisphere
} from "./objects.c";

export interface Object3D {
  type: string;
  position: Vector3;
  rotation: Vector3;
  scale: Vector3;
  visible: boolean;
  children: Element[];
  add(...objects: Object3D[]): Object3D;
}

export interface MaterialParameters {
  color?: string;
  map?: Resource | ImageHandle | (() => ImageHandle);
  roughness?: number;
  metalness?: number;
  transparent?: boolean;
  opacity?: number;
  depthWrite?: boolean;
  side?: number;
}

export const Group = three_group as unknown as { new (): Object3D };
export const Scene = three_scene as unknown as { new (): Object3D };
export const Mesh = three_mesh as unknown as {
  new (geometry: Element, material: Element): Object3D;
};
export const MeshBasicMaterial = function (...args: any[]) {
  return three_basic(args[0]);
} as unknown as { new (options?: MaterialParameters): Element };
export const MeshStandardMaterial = function (...args: any[]) {
  return three_standard(args[0]);
} as unknown as { new (options?: MaterialParameters): Element };
export const MeshLambertMaterial = function (...args: any[]) {
  return three_lambert(args[0]);
} as unknown as { new (options?: MaterialParameters): Element };
export const PlaneGeometry = function (...args: any[]) {
  return three_plane(args[0], args[1]);
} as unknown as { new (width?: number, height?: number): Element };
export const BoxGeometry = function (...args: any[]) {
  return three_box(args[0], args[1], args[2]);
} as unknown as { new (width?: number, height?: number, depth?: number): Element };
export const SphereGeometry = function (...args: any[]) {
  return three_sphere(args[0], args[1], args[2]);
} as unknown as {
  new (radius?: number, widthSegments?: number, heightSegments?: number): Element;
};
export const CircleGeometry = function (...args: any[]) {
  return three_circle(args[0], args[1]);
} as unknown as { new (radius?: number, segments?: number): Element };
export const DirectionalLight = function (...args: any[]) {
  return three_directional(args[0], args[1]);
} as unknown as { new (color?: string, intensity?: number): Object3D };
export const AmbientLight = function (...args: any[]) {
  return three_ambient(args[0], args[1]);
} as unknown as { new (color?: string, intensity?: number): Object3D };
export const HemisphereLight = function (...args: any[]) {
  return three_hemisphere(args[0], args[1], args[2]);
} as unknown as { new (sky?: string, ground?: string, intensity?: number): Object3D };
import {
  three_vector2,
  three_shape,
  three_shape_geometry,
  three_extrude
} from "./shapes.c";

export interface Vector2 {
  x: number;
  y: number;
}

export interface Shape {
  moveTo(x: number, y: number): Shape;
  lineTo(x: number, y: number): Shape;
  absarc(
    x: number,
    y: number,
    radius: number,
    startAngle: number,
    endAngle: number,
    clockwise?: boolean
  ): Shape;
  closePath(): Shape;
}

export interface ExtrudeOptions {
  depth?: number;
  bevelEnabled?: boolean;
  bevelSize?: number;
  bevelThickness?: number;
  bevelSegments?: number;
  curveSegments?: number;
}

export const Vector2 = function (...args: any[]) {
  return three_vector2(args[0], args[1]);
} as unknown as { new (x?: number, y?: number): Vector2 };
export const Shape = function (...args: any[]) {
  return three_shape(args[0]);
} as unknown as { new (points?: Vector2[]): Shape };
export const ShapeGeometry = function (...args: any[]) {
  return three_shape_geometry(args[0], args[1]);
} as unknown as { new (shape: Shape, curveSegments?: number): Element };
export const ExtrudeGeometry = function (...args: any[]) {
  return three_extrude(args[0], args[1]);
} as unknown as { new (shape: Shape, options?: ExtrudeOptions): Element };
