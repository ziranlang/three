import { three_vector3 } from "./objects.c";

// Values read by vector operations. These interfaces describe the underlying
// storage without recursively expanding the methods of every input class.
interface Matrix3Elements {
  readonly isMatrix3: boolean;
  readonly elements: number[];
}

interface Matrix4Elements {
  readonly isMatrix4: boolean;
  readonly elements: number[];
}

interface AttributeReader {
  getX(index: number): number;
  getY(index: number): number;
  getZ(index: number): number;
  getW(index: number): number;
}

interface VectorArithmetic<V> {
  setX(value: number): V;
  setY(value: number): V;
  getComponent(index: number): number;
  setComponent(index: number, value: number): V;
  addScalar(value: number): V;
  subScalar(value: number): V;
  addVectors(a: V, b: V): V;
  subVectors(a: V, b: V): V;
  addScaledVector(v: V, scale: number): V;
  multiply(v: V): V;
  divide(v: V): V;
  min(v: V): V;
  max(v: V): V;
  clamp(min: V, max: V): V;
  clampScalar(min: number, max: number): V;
  clampLength(min: number, max: number): V;
  floor(): V;
  ceil(): V;
  round(): V;
  roundToZero(): V;
  negate(): V;
  manhattanLength(): number;
  setLength(length: number): V;
  lerpVectors(a: V, b: V, alpha: number): V;
  fromBufferAttribute(attribute: AttributeReader, index: number): V;
  random(): V;
}

export interface Vector3 extends VectorArithmetic<Vector3> {
  x: number;
  y: number;
  z: number;
  isVector3: boolean;
  setZ(value: number): Vector3;
  manhattanDistanceTo(v: Vector3): number;
  angleTo(v: Vector3): number;
  multiplyVectors(a: Vector3, b: Vector3): Vector3;
  crossVectors(a: Vector3, b: Vector3): Vector3;
  setFromEuler(euler: { x: number; y: number; z: number; order: string }): Vector3;
  setFromColor(color: { r: number; g: number; b: number }): Vector3;
  setFromMatrixPosition(m: Matrix4Elements): Vector3;
  setFromMatrixScale(m: Matrix4Elements): Vector3;
  setFromMatrixColumn(m: Matrix4Elements, index: number): Vector3;
  setFromMatrix3Column(m: Matrix3Elements, index: number): Vector3;
  applyMatrix3(m: Matrix3Elements): Vector3;
  applyNormalMatrix(m: Matrix3Elements): Vector3;
  transformDirection(m: Matrix4Elements): Vector3;
  projectOnVector(v: Vector3): Vector3;
  projectOnPlane(normal: Vector3): Vector3;
  setFromSpherical(s: { radius: number; phi: number; theta: number }): Vector3;
  setFromSphericalCoords(radius: number, phi: number, theta: number): Vector3;
  setFromCylindrical(c: { radius: number; theta: number; y: number }): Vector3;
  setFromCylindricalCoords(radius: number, theta: number, y: number): Vector3;
  applyEuler(euler: { x: number; y: number; z: number; order: string }): Vector3;
  applyAxisAngle(axis: Vector3, angle: number): Vector3;
  applyQuaternion(q: { x: number; y: number; z: number; w: number }): Vector3;
  reflect(normal: Vector3): Vector3;
  project(camera: CameraMatrices): Vector3;
  unproject(camera: CameraMatrices): Vector3;
  randomDirection(): Vector3;
  set(x: number, y: number, z: number): Vector3;
  setScalar(value: number): Vector3;
  copy(other: Vector3): Vector3;
  clone(): Vector3;
  add(other: Vector3): Vector3;
  sub(other: Vector3): Vector3;
  multiplyScalar(scale: number): Vector3;
  divideScalar(scale: number): Vector3;
  dot(other: Vector3): number;
  length(): number;
  lengthSq(): number;
  normalize(): Vector3;
  distanceTo(other: Vector3): number;
  distanceToSquared(other: Vector3): number;
  lerp(other: Vector3, t: number): Vector3;
  toArray(array?: number[], offset?: number): number[];
  fromArray(array: number[], offset?: number): Vector3;
  equals(other: Vector3): boolean;
  cross(other: Vector3): Vector3;
  applyMatrix4(matrix: Matrix4Elements): Vector3;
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
  three_directional,
  three_ambient,
  three_hemisphere
} from "./objects.c";

interface ObjectOrientation {
  toJSON(meta?: any): any;
  customDepthMaterial?: Material;
  customDistanceMaterial?: Material;
  setRotationFromAxisAngle(axis: Vector3, angle: number): void;
  setRotationFromEuler(e: Euler): void;
  setRotationFromQuaternion(q: Quaternion): void;
  rotateOnAxis(axis: Vector3, angle: number): Object3D;
  rotateOnWorldAxis(axis: Vector3, angle: number): Object3D;
  applyQuaternion(q: Quaternion): Object3D;
  getWorldQuaternion(target: Quaternion): Quaternion;
  onBeforeRender(...args: any[]): void;
  onAfterRender(...args: any[]): void;
  onBeforeShadow(...args: any[]): void;
  onAfterShadow(...args: any[]): void;
  raycast(caster: Raycaster, hits: any[]): void;
}

export interface Object3D extends EventDispatcher, ObjectOrientation {
  name: string;
  isObject3D: boolean;
  matrix: Matrix4;
  matrixWorld: Matrix4;
  readonly modelViewMatrix: Matrix4;
  readonly normalMatrix: Matrix3;
  matrixAutoUpdate: boolean;
  matrixWorldAutoUpdate: boolean;
  matrixWorldNeedsUpdate: boolean;
  updateMatrix(): void;
  updateMatrixWorld(force?: boolean): void;
  updateWorldMatrix(updateParents?: boolean, updateChildren?: boolean): void;
  applyMatrix4(matrix: Matrix4): void;
  setRotationFromMatrix(matrix: Matrix4): void;
  getWorldPosition(target: Vector3): Vector3;
  getWorldDirection(target: Vector3): Vector3;
  getWorldScale(target: Vector3): Vector3;
  localToWorld(point: Vector3): Vector3;
  worldToLocal(point: Vector3): Vector3;
  attach(child: Object3D): Object3D;
  translateOnAxis(axis: Vector3, distance: number): Object3D;
  translateX(distance: number): Object3D;
  translateY(distance: number): Object3D;
  translateZ(distance: number): Object3D;
  rotateX(angle: number): Object3D;
  rotateY(angle: number): Object3D;
  rotateZ(angle: number): Object3D;
  readonly id: number;
  uuid: string;
  userData: Record<string, any>;
  up: Vector3;
  animations: AnimationClip[];
  castShadow: boolean;
  receiveShadow: boolean;
  frustumCulled: boolean;
  renderOrder: number;
  getObjectByName(name: string): Object3D | undefined;
  getObjectById(id: number): Object3D | undefined;
  getObjectByProperty(name: string, value: any): Object3D | undefined;
  getObjectsByProperty(name: string, value: any, target?: Object3D[]): Object3D[];
  traverseAncestors(callback: (object: Object3D) => void): void;
  parent: Object3D | null;
  layers: Layers;
  remove(...objects: Object3D[]): Object3D;
  removeFromParent(): Object3D;
  clear(): Object3D;
  traverse(callback: (object: Object3D) => void): void;
  traverseVisible(callback: (object: Object3D) => void): void;
  lookAt(x: number | Vector3, y?: number, z?: number): void;
  type: string;
  position: Vector3;
  rotation: Euler;
  quaternion: Quaternion;
  scale: Vector3;
  visible: boolean;
  children: Element[];
  add(...objects: Object3D[]): Object3D;
}

type MeshMap = Resource | ImageHandle | (() => ImageHandle) | Texture | null;

export interface MaterialParameters {
  color?: ColorRepresentation;
  map?: MeshMap;
  alphaMap?: Texture | null;
  aoMap?: Texture | null;
  lightMap?: Texture | null;
  envMap?: Texture | null;
  envMapRotation?: Euler;
  aoMapIntensity?: number;
  lightMapIntensity?: number;
  fog?: boolean;
  wireframe?: boolean;
  wireframeLinewidth?: number;
  wireframeLinecap?: string;
  wireframeLinejoin?: string;
  emissive?: ColorRepresentation;
  emissiveIntensity?: number;
  emissiveMap?: Texture | null;
  normalMap?: Texture | null;
  normalScale?: Vector2;
  normalMapType?: number;
  bumpMap?: Texture | null;
  bumpScale?: number;
  displacementMap?: Texture | null;
  displacementScale?: number;
  displacementBias?: number;
  flatShading?: boolean;
  envMapIntensity?: number;
  metalnessMap?: Texture | null;
  roughnessMap?: Texture | null;
  specularMap?: Texture | null;
  reflectivity?: number;
  refractionRatio?: number;
  combine?: number;
  roughness?: number;
  metalness?: number;
  transparent?: boolean;
  opacity?: number;
  depthWrite?: boolean;
  vertexColors?: boolean;
  side?: number;
}

export interface Group extends Object3D {
  clone(recursive?: boolean): Group;
  copy(source: Group, recursive?: boolean): Group;
  readonly isGroup: boolean;
}

export const Group = three_group as unknown as { new (): Group };

export interface Scene extends Object3D {
  readonly isScene: boolean;
  background: Color | Texture | null;
  environment: Texture | null;
  fog: Fog | FogExp2 | null;
  overrideMaterial: Material | MeshSurface | null;
  backgroundBlurriness: number;
  backgroundIntensity: number;
  environmentIntensity: number;
  backgroundRotation: Euler;
  environmentRotation: Euler;
  clone(recursive?: boolean): this;
  copy(source: Scene, recursive?: boolean): this;
}

interface MorphTargets {
  morphTargetInfluences?: number[];
  morphTargetDictionary?: Record<string, number>;
  updateMorphTargets(): void;
}

export interface Mesh extends Object3D, MorphTargets {
  raycast(caster: Raycaster, hits: any[]): void;
  readonly isMesh: true;
  count: number;
  geometry: Element | BufferGeometry | RadialGeometry | ContourGeometry;
  material: Element | MaterialProperties;
  getVertexPosition(index: number, target: Vector3): Vector3;
  copy(source: Mesh, recursive?: boolean): Mesh;
  clone(recursive?: boolean): Mesh;
}

export const Mesh = three_mesh as unknown as {
  new (
    geometry: Element | BufferGeometry | RadialGeometry | ContourGeometry,
    material: Element | MaterialProperties
  ): Mesh;
};

export interface DirectionalLight extends Light {
  shadow: ShadowSettings;
  readonly isDirectionalLight: boolean;
  target: Object3D;
}

export interface AmbientLight extends Light {
  readonly isAmbientLight: boolean;
}

export interface HemisphereLight extends Light {
  readonly isHemisphereLight: boolean;
  groundColor: Color;
}

export const DirectionalLight = function (...args: any[]) {
  return three_directional(args[0], args[1]);
} as unknown as { new (color?: string, intensity?: number): DirectionalLight };
export const AmbientLight = function (...args: any[]) {
  return three_ambient(args[0], args[1]);
} as unknown as { new (color?: string, intensity?: number): AmbientLight };
export const HemisphereLight = function (...args: any[]) {
  return three_hemisphere(args[0], args[1], args[2]);
} as unknown as {
  new (sky?: string, ground?: string, intensity?: number): HemisphereLight;
};
import { three_vector2, three_shape_types } from "./shapes.c";

export interface Vector2 extends VectorArithmetic<Vector2> {
  width: number;
  height: number;
  manhattanDistanceTo(v: Vector2): number;
  angleTo(v: Vector2): number;
  angle(): number;
  rotateAround(center: Vector2, angle: number): Vector2;
  x: number;
  y: number;
  isVector2: boolean;
  set(x: number, y: number): Vector2;
  setScalar(value: number): Vector2;
  copy(other: Vector2): Vector2;
  clone(): Vector2;
  add(other: Vector2): Vector2;
  sub(other: Vector2): Vector2;
  multiplyScalar(scale: number): Vector2;
  divideScalar(scale: number): Vector2;
  dot(other: Vector2): number;
  length(): number;
  lengthSq(): number;
  normalize(): Vector2;
  distanceTo(other: Vector2): number;
  distanceToSquared(other: Vector2): number;
  lerp(other: Vector2, t: number): Vector2;
  toArray(array?: number[], offset?: number): number[];
  fromArray(array: number[], offset?: number): Vector2;
  equals(other: Vector2): boolean;
  cross(other: Vector2): number;
  applyMatrix3(matrix: Matrix3Elements): Vector2;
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

interface ContourGeometry extends Element {
  type: string;
  uuid: string;
  name: string;
  parameters: {
    shapes: Shape | Shape[];
    curveSegments?: number;
    options?: ExtrudeOptions;
  };
  copy(source: ContourGeometry): this;
  toJSON(): any;
}

const contourTypes: any = three_shape_types();
export const ShapeGeometry = contourTypes.ShapeGeometry as {
  new (shape: Shape | Shape[], curveSegments?: number): ContourGeometry;
  fromJSON(data: any, shapes: Record<string, Shape>): ContourGeometry;
};
export const ExtrudeGeometry = contourTypes.ExtrudeGeometry as {
  new (shape: Shape | Shape[], options?: ExtrudeOptions): ContourGeometry;
  fromJSON(data: any, shapes: Record<string, Shape>): ContourGeometry;
};

import { three_constants } from "./constants.c";

const constants: any = three_constants();
export const REVISION = constants.REVISION as string;
export const MOUSE = constants.MOUSE as {
  LEFT: number;
  MIDDLE: number;
  RIGHT: number;
  ROTATE: number;
  DOLLY: number;
  PAN: number;
};
export const TOUCH = constants.TOUCH as {
  ROTATE: number;
  PAN: number;
  DOLLY_PAN: number;
  DOLLY_ROTATE: number;
};
export const CullFaceNone = constants.CullFaceNone as number;
export const CullFaceBack = constants.CullFaceBack as number;
export const CullFaceFront = constants.CullFaceFront as number;
export const CullFaceFrontBack = constants.CullFaceFrontBack as number;
export const BasicShadowMap = constants.BasicShadowMap as number;
export const PCFShadowMap = constants.PCFShadowMap as number;
export const PCFSoftShadowMap = constants.PCFSoftShadowMap as number;
export const VSMShadowMap = constants.VSMShadowMap as number;
export const FrontSide = constants.FrontSide as number;
export const BackSide = constants.BackSide as number;
export const DoubleSide = constants.DoubleSide as number;
export const NoBlending = constants.NoBlending as number;
export const NormalBlending = constants.NormalBlending as number;
export const AdditiveBlending = constants.AdditiveBlending as number;
export const SubtractiveBlending = constants.SubtractiveBlending as number;
export const MultiplyBlending = constants.MultiplyBlending as number;
export const CustomBlending = constants.CustomBlending as number;
export const AddEquation = constants.AddEquation as number;
export const SubtractEquation = constants.SubtractEquation as number;
export const ReverseSubtractEquation = constants.ReverseSubtractEquation as number;
export const MinEquation = constants.MinEquation as number;
export const MaxEquation = constants.MaxEquation as number;
export const ZeroFactor = constants.ZeroFactor as number;
export const OneFactor = constants.OneFactor as number;
export const SrcColorFactor = constants.SrcColorFactor as number;
export const OneMinusSrcColorFactor = constants.OneMinusSrcColorFactor as number;
export const SrcAlphaFactor = constants.SrcAlphaFactor as number;
export const OneMinusSrcAlphaFactor = constants.OneMinusSrcAlphaFactor as number;
export const DstAlphaFactor = constants.DstAlphaFactor as number;
export const OneMinusDstAlphaFactor = constants.OneMinusDstAlphaFactor as number;
export const DstColorFactor = constants.DstColorFactor as number;
export const OneMinusDstColorFactor = constants.OneMinusDstColorFactor as number;
export const SrcAlphaSaturateFactor = constants.SrcAlphaSaturateFactor as number;
export const ConstantColorFactor = constants.ConstantColorFactor as number;
export const OneMinusConstantColorFactor =
  constants.OneMinusConstantColorFactor as number;
export const ConstantAlphaFactor = constants.ConstantAlphaFactor as number;
export const OneMinusConstantAlphaFactor =
  constants.OneMinusConstantAlphaFactor as number;
export const NeverDepth = constants.NeverDepth as number;
export const AlwaysDepth = constants.AlwaysDepth as number;
export const LessDepth = constants.LessDepth as number;
export const LessEqualDepth = constants.LessEqualDepth as number;
export const EqualDepth = constants.EqualDepth as number;
export const GreaterEqualDepth = constants.GreaterEqualDepth as number;
export const GreaterDepth = constants.GreaterDepth as number;
export const NotEqualDepth = constants.NotEqualDepth as number;
export const MultiplyOperation = constants.MultiplyOperation as number;
export const MixOperation = constants.MixOperation as number;
export const AddOperation = constants.AddOperation as number;
export const NoToneMapping = constants.NoToneMapping as number;
export const LinearToneMapping = constants.LinearToneMapping as number;
export const ReinhardToneMapping = constants.ReinhardToneMapping as number;
export const CineonToneMapping = constants.CineonToneMapping as number;
export const ACESFilmicToneMapping = constants.ACESFilmicToneMapping as number;
export const CustomToneMapping = constants.CustomToneMapping as number;
export const AgXToneMapping = constants.AgXToneMapping as number;
export const NeutralToneMapping = constants.NeutralToneMapping as number;
export const AttachedBindMode = constants.AttachedBindMode as string;
export const DetachedBindMode = constants.DetachedBindMode as string;
export const UVMapping = constants.UVMapping as number;
export const CubeReflectionMapping = constants.CubeReflectionMapping as number;
export const CubeRefractionMapping = constants.CubeRefractionMapping as number;
export const EquirectangularReflectionMapping =
  constants.EquirectangularReflectionMapping as number;
export const EquirectangularRefractionMapping =
  constants.EquirectangularRefractionMapping as number;
export const CubeUVReflectionMapping = constants.CubeUVReflectionMapping as number;
export const RepeatWrapping = constants.RepeatWrapping as number;
export const ClampToEdgeWrapping = constants.ClampToEdgeWrapping as number;
export const MirroredRepeatWrapping = constants.MirroredRepeatWrapping as number;
export const NearestFilter = constants.NearestFilter as number;
export const NearestMipmapNearestFilter =
  constants.NearestMipmapNearestFilter as number;
export const NearestMipMapNearestFilter =
  constants.NearestMipMapNearestFilter as number;
export const NearestMipmapLinearFilter = constants.NearestMipmapLinearFilter as number;
export const NearestMipMapLinearFilter = constants.NearestMipMapLinearFilter as number;
export const LinearFilter = constants.LinearFilter as number;
export const LinearMipmapNearestFilter = constants.LinearMipmapNearestFilter as number;
export const LinearMipMapNearestFilter = constants.LinearMipMapNearestFilter as number;
export const LinearMipmapLinearFilter = constants.LinearMipmapLinearFilter as number;
export const LinearMipMapLinearFilter = constants.LinearMipMapLinearFilter as number;
export const UnsignedByteType = constants.UnsignedByteType as number;
export const ByteType = constants.ByteType as number;
export const ShortType = constants.ShortType as number;
export const UnsignedShortType = constants.UnsignedShortType as number;
export const IntType = constants.IntType as number;
export const UnsignedIntType = constants.UnsignedIntType as number;
export const FloatType = constants.FloatType as number;
export const HalfFloatType = constants.HalfFloatType as number;
export const UnsignedShort4444Type = constants.UnsignedShort4444Type as number;
export const UnsignedShort5551Type = constants.UnsignedShort5551Type as number;
export const UnsignedInt248Type = constants.UnsignedInt248Type as number;
export const UnsignedInt5999Type = constants.UnsignedInt5999Type as number;
export const UnsignedInt101111Type = constants.UnsignedInt101111Type as number;
export const AlphaFormat = constants.AlphaFormat as number;
export const RGBFormat = constants.RGBFormat as number;
export const RGBAFormat = constants.RGBAFormat as number;
export const DepthFormat = constants.DepthFormat as number;
export const DepthStencilFormat = constants.DepthStencilFormat as number;
export const RedFormat = constants.RedFormat as number;
export const RedIntegerFormat = constants.RedIntegerFormat as number;
export const RGFormat = constants.RGFormat as number;
export const RGIntegerFormat = constants.RGIntegerFormat as number;
export const RGBIntegerFormat = constants.RGBIntegerFormat as number;
export const RGBAIntegerFormat = constants.RGBAIntegerFormat as number;
export const RGB_S3TC_DXT1_Format = constants.RGB_S3TC_DXT1_Format as number;
export const RGBA_S3TC_DXT1_Format = constants.RGBA_S3TC_DXT1_Format as number;
export const RGBA_S3TC_DXT3_Format = constants.RGBA_S3TC_DXT3_Format as number;
export const RGBA_S3TC_DXT5_Format = constants.RGBA_S3TC_DXT5_Format as number;
export const RGB_PVRTC_4BPPV1_Format = constants.RGB_PVRTC_4BPPV1_Format as number;
export const RGB_PVRTC_2BPPV1_Format = constants.RGB_PVRTC_2BPPV1_Format as number;
export const RGBA_PVRTC_4BPPV1_Format = constants.RGBA_PVRTC_4BPPV1_Format as number;
export const RGBA_PVRTC_2BPPV1_Format = constants.RGBA_PVRTC_2BPPV1_Format as number;
export const RGB_ETC1_Format = constants.RGB_ETC1_Format as number;
export const RGB_ETC2_Format = constants.RGB_ETC2_Format as number;
export const RGBA_ETC2_EAC_Format = constants.RGBA_ETC2_EAC_Format as number;
export const RGBA_ASTC_4x4_Format = constants.RGBA_ASTC_4x4_Format as number;
export const RGBA_ASTC_5x4_Format = constants.RGBA_ASTC_5x4_Format as number;
export const RGBA_ASTC_5x5_Format = constants.RGBA_ASTC_5x5_Format as number;
export const RGBA_ASTC_6x5_Format = constants.RGBA_ASTC_6x5_Format as number;
export const RGBA_ASTC_6x6_Format = constants.RGBA_ASTC_6x6_Format as number;
export const RGBA_ASTC_8x5_Format = constants.RGBA_ASTC_8x5_Format as number;
export const RGBA_ASTC_8x6_Format = constants.RGBA_ASTC_8x6_Format as number;
export const RGBA_ASTC_8x8_Format = constants.RGBA_ASTC_8x8_Format as number;
export const RGBA_ASTC_10x5_Format = constants.RGBA_ASTC_10x5_Format as number;
export const RGBA_ASTC_10x6_Format = constants.RGBA_ASTC_10x6_Format as number;
export const RGBA_ASTC_10x8_Format = constants.RGBA_ASTC_10x8_Format as number;
export const RGBA_ASTC_10x10_Format = constants.RGBA_ASTC_10x10_Format as number;
export const RGBA_ASTC_12x10_Format = constants.RGBA_ASTC_12x10_Format as number;
export const RGBA_ASTC_12x12_Format = constants.RGBA_ASTC_12x12_Format as number;
export const RGBA_BPTC_Format = constants.RGBA_BPTC_Format as number;
export const RGB_BPTC_SIGNED_Format = constants.RGB_BPTC_SIGNED_Format as number;
export const RGB_BPTC_UNSIGNED_Format = constants.RGB_BPTC_UNSIGNED_Format as number;
export const RED_RGTC1_Format = constants.RED_RGTC1_Format as number;
export const SIGNED_RED_RGTC1_Format = constants.SIGNED_RED_RGTC1_Format as number;
export const RED_GREEN_RGTC2_Format = constants.RED_GREEN_RGTC2_Format as number;
export const SIGNED_RED_GREEN_RGTC2_Format =
  constants.SIGNED_RED_GREEN_RGTC2_Format as number;
export const LoopOnce = constants.LoopOnce as number;
export const LoopRepeat = constants.LoopRepeat as number;
export const LoopPingPong = constants.LoopPingPong as number;
export const InterpolateDiscrete = constants.InterpolateDiscrete as number;
export const InterpolateLinear = constants.InterpolateLinear as number;
export const InterpolateSmooth = constants.InterpolateSmooth as number;
export const ZeroCurvatureEnding = constants.ZeroCurvatureEnding as number;
export const ZeroSlopeEnding = constants.ZeroSlopeEnding as number;
export const WrapAroundEnding = constants.WrapAroundEnding as number;
export const NormalAnimationBlendMode = constants.NormalAnimationBlendMode as number;
export const AdditiveAnimationBlendMode =
  constants.AdditiveAnimationBlendMode as number;
export const TrianglesDrawMode = constants.TrianglesDrawMode as number;
export const TriangleStripDrawMode = constants.TriangleStripDrawMode as number;
export const TriangleFanDrawMode = constants.TriangleFanDrawMode as number;
export const BasicDepthPacking = constants.BasicDepthPacking as number;
export const RGBADepthPacking = constants.RGBADepthPacking as number;
export const RGBDepthPacking = constants.RGBDepthPacking as number;
export const RGDepthPacking = constants.RGDepthPacking as number;
export const TangentSpaceNormalMap = constants.TangentSpaceNormalMap as number;
export const ObjectSpaceNormalMap = constants.ObjectSpaceNormalMap as number;
export const NoColorSpace = constants.NoColorSpace as string;
export const SRGBColorSpace = constants.SRGBColorSpace as string;
export const LinearSRGBColorSpace = constants.LinearSRGBColorSpace as string;
export const LinearTransfer = constants.LinearTransfer as string;
export const SRGBTransfer = constants.SRGBTransfer as string;
export const ZeroStencilOp = constants.ZeroStencilOp as number;
export const KeepStencilOp = constants.KeepStencilOp as number;
export const ReplaceStencilOp = constants.ReplaceStencilOp as number;
export const IncrementStencilOp = constants.IncrementStencilOp as number;
export const DecrementStencilOp = constants.DecrementStencilOp as number;
export const IncrementWrapStencilOp = constants.IncrementWrapStencilOp as number;
export const DecrementWrapStencilOp = constants.DecrementWrapStencilOp as number;
export const InvertStencilOp = constants.InvertStencilOp as number;
export const NeverStencilFunc = constants.NeverStencilFunc as number;
export const LessStencilFunc = constants.LessStencilFunc as number;
export const EqualStencilFunc = constants.EqualStencilFunc as number;
export const LessEqualStencilFunc = constants.LessEqualStencilFunc as number;
export const GreaterStencilFunc = constants.GreaterStencilFunc as number;
export const NotEqualStencilFunc = constants.NotEqualStencilFunc as number;
export const GreaterEqualStencilFunc = constants.GreaterEqualStencilFunc as number;
export const AlwaysStencilFunc = constants.AlwaysStencilFunc as number;
export const NeverCompare = constants.NeverCompare as number;
export const LessCompare = constants.LessCompare as number;
export const EqualCompare = constants.EqualCompare as number;
export const LessEqualCompare = constants.LessEqualCompare as number;
export const GreaterCompare = constants.GreaterCompare as number;
export const NotEqualCompare = constants.NotEqualCompare as number;
export const GreaterEqualCompare = constants.GreaterEqualCompare as number;
export const AlwaysCompare = constants.AlwaysCompare as number;
export const StaticDrawUsage = constants.StaticDrawUsage as number;
export const DynamicDrawUsage = constants.DynamicDrawUsage as number;
export const StreamDrawUsage = constants.StreamDrawUsage as number;
export const StaticReadUsage = constants.StaticReadUsage as number;
export const DynamicReadUsage = constants.DynamicReadUsage as number;
export const StreamReadUsage = constants.StreamReadUsage as number;
export const StaticCopyUsage = constants.StaticCopyUsage as number;
export const DynamicCopyUsage = constants.DynamicCopyUsage as number;
export const StreamCopyUsage = constants.StreamCopyUsage as number;
export const GLSL1 = constants.GLSL1 as string;
export const GLSL3 = constants.GLSL3 as string;
export const WebGLCoordinateSystem = constants.WebGLCoordinateSystem as number;
export const WebGPUCoordinateSystem = constants.WebGPUCoordinateSystem as number;
export const TimestampQuery = constants.TimestampQuery as {
  COMPUTE: string;
  RENDER: string;
};
export const InterpolationSamplingType = constants.InterpolationSamplingType as {
  PERSPECTIVE: string;
  LINEAR: string;
  FLAT: string;
};
export const InterpolationSamplingMode = constants.InterpolationSamplingMode as {
  NORMAL: string;
  CENTROID: string;
  SAMPLE: string;
  FIRST: string;
  EITHER: string;
};

import {
  three_attributes,
  three_gl_attribute,
  three_data_utils,
  three_buffer_geometry
} from "./buffers.c";

export const DataUtils = three_data_utils() as {
  toHalfFloat(value: number): number;
  fromHalfFloat(bits: number): number;
};

export interface BufferStorage {
  onUpload(callback: () => void): this;
  onUploadCallback(): void;
  set needsUpdate(value: boolean);
  array: number[];
  count: number;
  usage: number;
  version: number;
  updateRanges: { start: number; count: number }[];
  setUsage(usage: number): BufferStorage;
  addUpdateRange(start: number, count: number): void;
  clearUpdateRanges(): void;
  set(values: number[], offset?: number): BufferStorage;
}

export interface AttributeComponents {
  array: number[];
  count: number;
  itemSize: number;
  normalized: boolean;
  getX(index: number): number;
  getY(index: number): number;
  getZ(index: number): number;
  getW(index: number): number;
  setX(index: number, x: number): AttributeComponents;
  setY(index: number, y: number): AttributeComponents;
  setZ(index: number, z: number): AttributeComponents;
  setW(index: number, w: number): AttributeComponents;
  setXY(index: number, x: number, y: number): AttributeComponents;
  setXYZ(index: number, x: number, y: number, z: number): AttributeComponents;
  setXYZW(
    index: number,
    x: number,
    y: number,
    z: number,
    w: number
  ): AttributeComponents;
  getComponent(index: number, component: number): number;
  setComponent(index: number, component: number, value: number): AttributeComponents;
}

interface AttributeTransform<T> {
  applyMatrix4(matrix: Matrix4Elements): T;
  applyNormalMatrix(matrix: Matrix3Elements): T;
  transformDirection(matrix: Matrix4Elements): T;
}

export interface BufferAttribute
  extends AttributeComponents, BufferStorage, AttributeTransform<BufferAttribute> {
  setUsage(usage: number): BufferAttribute;
  readonly id: number;
  name: string;
  gpuType: number;
  copy(source: BufferAttribute): BufferAttribute;
  copyAt(index: number, source: BufferAttribute, sourceIndex: number): BufferAttribute;
  copyArray(array: ArrayLike<number>): BufferAttribute;
  clone(): BufferAttribute;
  toJSON(): {
    itemSize: number;
    type: string;
    array: number[];
    normalized: boolean;
    name?: string;
    usage?: number;
    meshPerAttribute?: number;
    isInstancedBufferAttribute?: boolean;
  };
  applyMatrix3(matrix: Matrix3Elements): BufferAttribute;
}

export interface InterleavedBuffer extends BufferStorage {
  clone(data: any): this;
  toJSON(data: any): any;
  setUsage(usage: number): InterleavedBuffer;
  readonly uuid: string;
  copy(source: InterleavedBuffer): InterleavedBuffer;
  copyAt(
    index: number,
    source: InterleavedBuffer,
    sourceIndex: number
  ): InterleavedBuffer;
  stride: number;
}

export interface InterleavedBufferAttribute
  extends AttributeComponents, AttributeTransform<InterleavedBufferAttribute> {
  set needsUpdate(value: boolean);
  clone(data?: any): InterleavedBufferAttribute | BufferAttribute;
  toJSON(data?: any): any;
  data: InterleavedBuffer;
  offset: number;
}

export interface InstancedBufferAttribute extends BufferAttribute {
  readonly isInstancedBufferAttribute: boolean;
  meshPerAttribute: number;
}

export interface InstancedInterleavedBuffer extends InterleavedBuffer {
  readonly isInstancedInterleavedBuffer: boolean;
  meshPerAttribute: number;
}

export interface GLBufferAttribute {
  readonly isGLBufferAttribute: boolean;
  name: string;
  readonly version: number;
  set needsUpdate(value: boolean);
  buffer: unknown;
  type: number;
  itemSize: number;
  elementSize: number;
  count: number;
  normalized: boolean;
  setBuffer(buffer: unknown): GLBufferAttribute;
  setItemSize(size: number): GLBufferAttribute;
  setType(type: number, elementSize: number): GLBufferAttribute;
  setCount(count: number): GLBufferAttribute;
}

const attributeTypes: any = three_attributes();
export type TypedAttributeConstructor = {
  new (
    array: number[] | number,
    itemSize: number,
    normalized?: boolean
  ): BufferAttribute;
};
export const BufferAttribute = attributeTypes.BufferAttribute as {
  new (array: number[], itemSize: number, normalized?: boolean): BufferAttribute;
};
export const Int8BufferAttribute =
  attributeTypes.Int8BufferAttribute as TypedAttributeConstructor;
export const Uint8BufferAttribute =
  attributeTypes.Uint8BufferAttribute as TypedAttributeConstructor;
export const Uint8ClampedBufferAttribute =
  attributeTypes.Uint8ClampedBufferAttribute as TypedAttributeConstructor;
export const Int16BufferAttribute =
  attributeTypes.Int16BufferAttribute as TypedAttributeConstructor;
export const Uint16BufferAttribute =
  attributeTypes.Uint16BufferAttribute as TypedAttributeConstructor;
export const Int32BufferAttribute =
  attributeTypes.Int32BufferAttribute as TypedAttributeConstructor;
export const Uint32BufferAttribute =
  attributeTypes.Uint32BufferAttribute as TypedAttributeConstructor;
export const Float16BufferAttribute =
  attributeTypes.Float16BufferAttribute as TypedAttributeConstructor;
export const Float32BufferAttribute =
  attributeTypes.Float32BufferAttribute as TypedAttributeConstructor;
export const InterleavedBuffer = attributeTypes.InterleavedBuffer as {
  new (array: number[], stride: number): InterleavedBuffer;
};
export const InterleavedBufferAttribute = attributeTypes.InterleavedBufferAttribute as {
  new (
    data: InterleavedBuffer,
    itemSize: number,
    offset: number,
    normalized?: boolean
  ): InterleavedBufferAttribute;
};
export const InstancedBufferAttribute = attributeTypes.InstancedBufferAttribute as {
  new (
    array: number[],
    itemSize: number,
    normalized?: boolean,
    meshPerAttribute?: number
  ): InstancedBufferAttribute;
};
export const InstancedInterleavedBuffer = attributeTypes.InstancedInterleavedBuffer as {
  new (
    array: number[],
    stride: number,
    meshPerAttribute?: number
  ): InstancedInterleavedBuffer;
};
export const GLBufferAttribute = function (...args: any[]) {
  return three_gl_attribute(args);
} as unknown as {
  new (
    buffer: unknown,
    type: number,
    itemSize: number,
    elementSize: number,
    count: number,
    normalized?: boolean
  ): GLBufferAttribute;
};

export interface BufferGeometry extends EventDispatcher {
  toJSON(): any;
  readonly id: number;
  readonly isBufferGeometry: true;
  uuid: string;
  name: string;
  userData: Record<string, any>;
  indirect: BufferAttribute | null;
  groups: { start: number; count: number; materialIndex: number }[];
  drawRange: { start: number; count: number };
  morphAttributes: Record<string, AttributeComponents[]>;
  morphTargetsRelative: boolean;
  boundingBox: Box3 | null;
  boundingSphere: Sphere | null;
  addGroup(start: number, count: number, materialIndex?: number): void;
  clearGroups(): void;
  setDrawRange(start: number, count: number): void;
  setIndirect(attribute: BufferAttribute | null): BufferGeometry;
  getIndirect(): BufferAttribute | null;
  clone(): BufferGeometry;
  copy(source: BufferGeometry): BufferGeometry;
  toNonIndexed(): BufferGeometry;
  dispose(): void;
  type: string;
  attributes: Record<string, AttributeComponents>;
  index: BufferAttribute | null;
  setAttribute(name: string, attribute: AttributeComponents): BufferGeometry;
  getAttribute(name: string): AttributeComponents;
  hasAttribute(name: string): boolean;
  deleteAttribute(name: string): BufferGeometry;
  setIndex(index: number[] | BufferAttribute | null): BufferGeometry;
  getIndex(): BufferAttribute | null;
  setFromPoints(points: (Vector2 | Vector3)[]): BufferGeometry;
  computeBoundingBox(): void;
  computeBoundingSphere(): void;
  applyMatrix4(matrix: Matrix4): BufferGeometry;
  applyQuaternion(rotation: Quaternion): BufferGeometry;
  lookAt(target: Vector3): BufferGeometry;
  computeVertexNormals(): void;
  computeTangents(): void;
  normalizeNormals(): void;
  center(): BufferGeometry;
  rotateX(angle: number): BufferGeometry;
  rotateY(angle: number): BufferGeometry;
  rotateZ(angle: number): BufferGeometry;
  translate(x: number, y: number, z: number): BufferGeometry;
  scale(x: number, y: number, z: number): BufferGeometry;
}

export interface InstancedBufferGeometry extends BufferGeometry {
  readonly isInstancedBufferGeometry: true;
  copy(source: InstancedBufferGeometry): InstancedBufferGeometry;
  clone(): InstancedBufferGeometry;
  instanceCount: number;
}

export const BufferGeometry = function () {
  return three_buffer_geometry(false, spatial.attachGeometry);
} as unknown as { new (): BufferGeometry };
export const InstancedBufferGeometry = function () {
  return three_buffer_geometry(true, spatial.attachGeometry);
} as unknown as { new (): InstancedBufferGeometry };

import { three_core } from "./core.c";
import { three_scene_items } from "./objects.c";

const core: any = three_core();
import { three_numerics } from "./numerics.c";

const numerics: any = three_numerics();
const sceneItems: any = three_scene_items(numerics);

export interface EventDispatcher {
  addEventListener(type: string, handler: (event: any) => void): void;
  removeEventListener(type: string, handler: (event: any) => void): void;
  hasEventListener(type: string, handler: (event: any) => void): boolean;
  dispatchEvent(event: any): void;
}

export const EventDispatcher = core.EventDispatcher as { new (): EventDispatcher };

export interface Layers {
  mask: number;
  set(channel: number): void;
  enable(channel: number): void;
  disable(channel: number): void;
  enableAll(): void;
  disableAll(): void;
  toggle(channel: number): void;
  test(other: Layers): boolean;
  isEnabled(channel: number): boolean;
}

export const Layers = core.Layers as { new (): Layers };

export interface Clock {
  autoStart: boolean;
  running: boolean;
  elapsedTime: number;
  oldTime: number;
  startTime: number;
  start(): void;
  stop(): void;
  getDelta(): number;
  getElapsedTime(): number;
}

export const Clock = core.Clock as { new (autoStart?: boolean): Clock };

export interface Timer {
  connect(document: any): void;
  disconnect(): void;
  dispose(): void;
  update(timestamp?: number): Timer;
  reset(): Timer;
  setTimescale(timescale: number): Timer;
  getTimescale(): number;
  getDelta(): number;
  getElapsed(): number;
}

export const Timer = core.Timer as { new (): Timer };

export interface SceneNode extends Object3D {
  copy(source: Object3D, recursive?: boolean): SceneNode;
  clone(recursive?: boolean): SceneNode;
}

export const Object3D = sceneItems.Object3D as {
  new (): SceneNode;
  DEFAULT_UP: Vector3;
  DEFAULT_MATRIX_AUTO_UPDATE: boolean;
  DEFAULT_MATRIX_WORLD_AUTO_UPDATE: boolean;
};

export interface Bone extends Object3D {
  isBone: boolean;
  updateMatrixWorld(force?: boolean): void;
}

export const Bone = sceneItems.Bone as { new (): Bone };

interface ShadowSettings {
  camera: PerspectiveCamera | OrthographicCamera;
  mapSize: Vector2;
  map: any;
  mapPass: any;
  bias: number;
  normalBias: number;
  radius: number;
  intensity: number;
  blurSamples: number;
  autoUpdate: boolean;
  needsUpdate: boolean;
  dispose(): void;
}

export interface Light extends Object3D {
  copy(source: Light, recursive?: boolean): this;
  dispose(): void;
  isLight: boolean;
  intensity: number;
  color: Color;
}

export interface PointLight extends Light {
  shadow: ShadowSettings;
  readonly isPointLight: boolean;
  power: number;
  distance: number;
  decay: number;
}

export interface SpotLight extends Light {
  shadow: ShadowSettings;
  readonly isSpotLight: boolean;
  power: number;
  distance: number;
  decay: number;
  target: Object3D;
  map: Texture | null;
  angle: number;
  penumbra: number;
}

export const Light = sceneItems.Light as {
  new (color?: string, intensity?: number): Light;
};
export const PointLight = sceneItems.PointLight as {
  new (
    color?: string,
    intensity?: number,
    distance?: number,
    decay?: number
  ): PointLight;
};
export const SpotLight = sceneItems.SpotLight as {
  new (
    color?: string,
    intensity?: number,
    distance?: number,
    angle?: number,
    penumbra?: number,
    decay?: number
  ): SpotLight;
};

export interface RadialGeometry {
  name: string;
  copy(source: RadialGeometry): this;
  type: string;
  parameters: Record<string, any>;
  tag: string;
  props: any;
  children: Element[];
}

export const RingGeometry = sceneItems.RingGeometry as {
  new (
    innerRadius?: number,
    outerRadius?: number,
    thetaSegments?: number,
    phiSegments?: number,
    thetaStart?: number,
    thetaLength?: number
  ): RadialGeometry;
  fromJSON(data: Record<string, any>): RadialGeometry;
};
export const CylinderGeometry = sceneItems.CylinderGeometry as {
  new (
    radiusTop?: number,
    radiusBottom?: number,
    height?: number,
    radialSegments?: number,
    heightSegments?: number,
    openEnded?: boolean,
    thetaStart?: number,
    thetaLength?: number
  ): RadialGeometry;
  fromJSON(data: Record<string, any>): RadialGeometry;
};
export const ConeGeometry = sceneItems.ConeGeometry as {
  new (
    radius?: number,
    height?: number,
    radialSegments?: number,
    heightSegments?: number,
    openEnded?: boolean,
    thetaStart?: number,
    thetaLength?: number
  ): RadialGeometry;
  fromJSON(data: Record<string, any>): RadialGeometry;
};

export const MathUtils = numerics.MathUtils as {
  setQuaternionFromProperEuler(
    q: Quaternion,
    a: number,
    b: number,
    c: number,
    order: string
  ): void;
  generateUUID(): string;
  randInt(low: number, high: number): number;
  randFloat(low: number, high: number): number;
  randFloatSpread(range: number): number;
  seededRandom(seed?: number): number;
  normalize(value: number, array: number[]): number;
  denormalize(value: number, array: number[]): number;
  DEG2RAD: number;
  RAD2DEG: number;
  clamp(value: number, min: number, max: number): number;
  euclideanModulo(n: number, m: number): number;
  mapLinear(x: number, a1: number, a2: number, b1: number, b2: number): number;
  inverseLerp(x: number, y: number, value: number): number;
  lerp(x: number, y: number, t: number): number;
  damp(x: number, y: number, lambda: number, dt: number): number;
  pingpong(x: number, length?: number): number;
  smoothstep(x: number, min: number, max: number): number;
  smootherstep(x: number, min: number, max: number): number;
  degToRad(degrees: number): number;
  radToDeg(radians: number): number;
  isPowerOfTwo(value: number): boolean;
  ceilPowerOfTwo(value: number): number;
  floorPowerOfTwo(value: number): number;
};

export interface Matrix2 {
  isMatrix2: boolean;
  elements: number[];
  identity(): Matrix2;
  set(...elements: number[]): Matrix2;
  fromArray(array: number[], offset?: number): Matrix2;
  toArray(array?: number[], offset?: number): number[];
  copy(matrix: Matrix2): Matrix2;
  clone(): Matrix2;
  multiply(m: Matrix2): Matrix2;
  premultiply(m: Matrix2): Matrix2;
  multiplyMatrices(a: Matrix2, b: Matrix2): Matrix2;
  multiplyScalar(n: number): Matrix2;
  transpose(): Matrix2;
  determinant(): number;
  invert(): Matrix2;
}

export const Matrix2 = numerics.Matrix2 as { new (...values: number[]): Matrix2 };

export interface Matrix3 {
  equals(other: Matrix3Elements): boolean;
  extractBasis(x: Vector3, y: Vector3, z: Vector3): Matrix3;
  setFromMatrix4(source: Matrix4Elements): Matrix3;
  getNormalMatrix(source: Matrix4Elements): Matrix3;
  transposeIntoArray(array: number[]): Matrix3;
  setUvTransform(
    tx: number,
    ty: number,
    sx: number,
    sy: number,
    angle: number,
    cx: number,
    cy: number
  ): Matrix3;
  scale(sx: number, sy: number): Matrix3;
  rotate(angle: number): Matrix3;
  translate(tx: number, ty: number): Matrix3;
  isMatrix3: boolean;
  elements: number[];
  identity(): Matrix3;
  set(...elements: number[]): Matrix3;
  fromArray(array: number[], offset?: number): Matrix3;
  toArray(array?: number[], offset?: number): number[];
  copy(matrix: Matrix3): Matrix3;
  clone(): Matrix3;
  multiply(m: Matrix3): Matrix3;
  premultiply(m: Matrix3): Matrix3;
  multiplyMatrices(a: Matrix3, b: Matrix3): Matrix3;
  multiplyScalar(n: number): Matrix3;
  transpose(): Matrix3;
  determinant(): number;
  invert(): Matrix3;
  makeTranslation(x: number, y: number): Matrix3;
  makeScale(x: number, y: number): Matrix3;
  makeRotation(angle: number): Matrix3;
}

export const Matrix3 = numerics.Matrix3 as { new (...values: number[]): Matrix3 };

export interface Vector4 extends VectorArithmetic<Vector4> {
  width: number;
  height: number;
  setZ(value: number): Vector4;
  setW(value: number): Vector4;
  setAxisAngleFromQuaternion(q: {
    x: number;
    y: number;
    z: number;
    w: number;
  }): Vector4;
  setAxisAngleFromRotationMatrix(m: Matrix4Elements): Vector4;
  setFromMatrixPosition(matrix: Matrix4): Vector4;
  x: number;
  y: number;
  z: number;
  w: number;
  isVector4: boolean;
  set(x: number, y: number, z: number, w: number): Vector4;
  setScalar(value: number): Vector4;
  copy(other: Vector4): Vector4;
  clone(): Vector4;
  add(other: Vector4): Vector4;
  sub(other: Vector4): Vector4;
  multiplyScalar(scale: number): Vector4;
  divideScalar(scale: number): Vector4;
  dot(other: Vector4): number;
  length(): number;
  lengthSq(): number;
  normalize(): Vector4;
  distanceTo(other: Vector4): number;
  distanceToSquared(other: Vector4): number;
  lerp(other: Vector4, t: number): Vector4;
  toArray(array?: number[], offset?: number): number[];
  fromArray(array: number[], offset?: number): Vector4;
  equals(other: Vector4): boolean;
  applyMatrix4(matrix: Matrix4): Vector4;
}

export const Vector4 = numerics.Vector4 as {
  new (x?: number, y?: number, z?: number, w?: number): Vector4;
};

export interface Matrix4 {
  makeRotationFromEuler(rotation: Euler): Matrix4;
  compose(position: Vector3, rotation: Quaternion, scale: Vector3): Matrix4;
  decompose(position: Vector3, rotation: Quaternion, scale: Vector3): Matrix4;
  makeRotationAxis(axis: Vector3, angle: number): Matrix4;
  makeRotationFromQuaternion(rotation: Quaternion): Matrix4;
  equals(other: Matrix4Elements): boolean;
  extractBasis(x: Vector3, y: Vector3, z: Vector3): Matrix4;
  setFromMatrix3(source: Matrix3Elements): Matrix4;
  copyPosition(source: Matrix4Elements): Matrix4;
  setPosition(x: Vector3 | number, y?: number, z?: number): Matrix4;
  makeBasis(x: Point3, y: Point3, z: Point3): Matrix4;
  scale(v: Point3): Matrix4;
  getMaxScaleOnAxis(): number;
  makeShear(
    xy: number,
    xz: number,
    yx: number,
    yz: number,
    zx: number,
    zy: number
  ): Matrix4;
  extractRotation(source: Matrix4Elements): Matrix4;
  lookAt(eye: Point3, target: Point3, up: Point3): Matrix4;
  makePerspective(
    left: number,
    right: number,
    top: number,
    bottom: number,
    near: number,
    far: number,
    coordinateSystem?: number,
    reversedDepth?: boolean
  ): Matrix4;
  makeOrthographic(
    left: number,
    right: number,
    top: number,
    bottom: number,
    near: number,
    far: number,
    coordinateSystem?: number,
    reversedDepth?: boolean
  ): Matrix4;
  isMatrix4: boolean;
  elements: number[];
  identity(): Matrix4;
  set(...elements: number[]): Matrix4;
  fromArray(array: number[], offset?: number): Matrix4;
  toArray(array?: number[], offset?: number): number[];
  copy(matrix: Matrix4): Matrix4;
  clone(): Matrix4;
  multiply(m: Matrix4): Matrix4;
  premultiply(m: Matrix4): Matrix4;
  multiplyMatrices(a: Matrix4, b: Matrix4): Matrix4;
  multiplyScalar(n: number): Matrix4;
  transpose(): Matrix4;
  determinant(): number;
  invert(): Matrix4;
  makeTranslation(x: number, y: number, z: number): Matrix4;
  makeScale(x: number, y: number, z: number): Matrix4;
  makeRotationX(angle: number): Matrix4;
  makeRotationY(angle: number): Matrix4;
  makeRotationZ(angle: number): Matrix4;
}

export const Matrix4 = numerics.Matrix4 as { new (...values: number[]): Matrix4 };

export interface Spherical {
  radius: number;
  phi: number;
  theta: number;
  set(radius: number, phi: number, theta: number): Spherical;
  copy(source: Spherical): Spherical;
  clone(): Spherical;
  setFromVector3(v: Vector3): Spherical;
  setFromCartesianCoords(x: number, y: number, z: number): Spherical;
  makeSafe(): Spherical;
}

export const Spherical = numerics.Spherical as {
  new (radius?: number, phi?: number, theta?: number): Spherical;
};

export interface Cylindrical {
  radius: number;
  theta: number;
  y: number;
  set(radius: number, theta: number, y: number): Cylindrical;
  copy(source: Cylindrical): Cylindrical;
  clone(): Cylindrical;
  setFromVector3(v: Vector3): Cylindrical;
  setFromCartesianCoords(x: number, y: number, z: number): Cylindrical;
}

export const Cylindrical = numerics.Cylindrical as {
  new (radius?: number, theta?: number, y?: number): Cylindrical;
};

export interface Euler {
  setFromRotationMatrix(
    matrix: Matrix4Elements,
    order?: string,
    update?: boolean
  ): Euler;
  setFromQuaternion(rotation: Quaternion, order?: string, update?: boolean): Euler;
  reorder(order: string): Euler;
  readonly isEuler: true;
  setFromVector3(vector: Vector3, order?: string): Euler;
  equals(other: Euler): boolean;
  x: number;
  y: number;
  z: number;
  order: string;
  set(x: number, y: number, z: number, order?: string): Euler;
  copy(source: Euler): Euler;
  clone(): Euler;
  toArray(): any[];
  fromArray(values: any[]): Euler;
}

export const Euler = numerics.Euler as {
  DEFAULT_ORDER: string;
  new (x?: number, y?: number, z?: number, order?: string): Euler;
};

export const Scene = three_scene(Euler) as { new (): Scene };

export interface Quaternion {
  random(): Quaternion;
  setFromRotationMatrix(matrix: Matrix4Elements): Quaternion;
  setFromUnitVectors(from: Vector3, to: Vector3): Quaternion;
  readonly isQuaternion: true;
  equals(other: Quaternion): boolean;
  angleTo(target: Quaternion): number;
  rotateTowards(target: Quaternion, step: number): Quaternion;
  slerp(target: Quaternion, t: number): Quaternion;
  slerpQuaternions(left: Quaternion, right: Quaternion, t: number): Quaternion;
  fromBufferAttribute(attribute: AttributeReader, index: number): Quaternion;
  multiplyQuaternions(left: Quaternion, right: Quaternion): Quaternion;
  toJSON(): number[];
  x: number;
  y: number;
  z: number;
  w: number;
  set(x: number, y: number, z: number, w: number): Quaternion;
  copy(source: Quaternion): Quaternion;
  clone(): Quaternion;
  toArray(): any[];
  fromArray(values: any[]): Quaternion;
  dot(q: Quaternion): number;
  length(): number;
  lengthSq(): number;
  normalize(): Quaternion;
  setFromAxisAngle(axis: Vector3, angle: number): Quaternion;
  setFromEuler(euler: Euler): Quaternion;
  multiply(q: Quaternion): Quaternion;
  premultiply(q: Quaternion): Quaternion;
  conjugate(): Quaternion;
  invert(): Quaternion;
  identity(): Quaternion;
}

export const Quaternion = numerics.Quaternion as {
  slerpFlat(
    dst: number[],
    dstOffset: number,
    left: number[],
    leftOffset: number,
    right: number[],
    rightOffset: number,
    t: number
  ): void;
  multiplyQuaternionsFlat(
    dst: number[],
    dstOffset: number,
    left: number[],
    leftOffset: number,
    right: number[],
    rightOffset: number
  ): number[];
  new (x?: number, y?: number, z?: number, w?: number): Quaternion;
};

import { three_curves } from "./curves.c";

const curves: any = three_curves();
export const ShapeUtils = curves.ShapeUtils as {
  triangulateShape(contour: Vector2[], holes: Vector2[][]): number[][];
  area(points: Vector2[]): number;
  isClockWise(points: Vector2[]): boolean;
};

export interface Curve {
  needsUpdate: boolean;
  getTangentAt(u: number, target?: Vector2): Vector2;
  copy(source: this): this;
  clone(): this;
  toJSON(): Record<string, any>;
  fromJSON(data: Record<string, any>): this;
  type: string;
  arcLengthDivisions: number;
  getPoint(t: number, target?: Vector2): Vector2;
  getPointAt(u: number, target?: Vector2): Vector2;
  getPoints(divisions?: number): Vector2[];
  getSpacedPoints(divisions?: number): Vector2[];
  getTangent(t: number, target?: Vector2): Vector2;
  getLength(): number;
  getLengths(divisions?: number): number[];
  updateArcLengths(): void;
  getUtoTmapping(u: number, distance?: number): number;
}

export interface LineCurve extends Curve {
  v1: Vector2;
  v2: Vector2;
}

export const LineCurve = curves.LineCurve as {
  new (v1?: Vector2, v2?: Vector2): LineCurve;
};

export interface QuadraticBezierCurve extends Curve {
  v0: Vector2;
  v1: Vector2;
  v2: Vector2;
}

export const QuadraticBezierCurve = curves.QuadraticBezierCurve as {
  new (v0?: Vector2, v1?: Vector2, v2?: Vector2): QuadraticBezierCurve;
};

export interface CubicBezierCurve extends Curve {
  v0: Vector2;
  v1: Vector2;
  v2: Vector2;
  v3: Vector2;
}

export const CubicBezierCurve = curves.CubicBezierCurve as {
  new (v0?: Vector2, v1?: Vector2, v2?: Vector2, v3?: Vector2): CubicBezierCurve;
};

export interface Curve3 {
  needsUpdate: boolean;
  computeFrenetFrames(
    segments: number,
    closed?: boolean
  ): { tangents: Vector3[]; normals: Vector3[]; binormals: Vector3[] };
  getTangentAt(u: number, target?: Vector3): Vector3;
  copy(source: this): this;
  clone(): this;
  toJSON(): Record<string, any>;
  fromJSON(data: Record<string, any>): this;
  type: string;
  arcLengthDivisions: number;
  getPoint(t: number, target?: Vector3): Vector3;
  getPointAt(u: number, target?: Vector3): Vector3;
  getPoints(divisions?: number): Vector3[];
  getSpacedPoints(divisions?: number): Vector3[];
  getTangent(t: number, target?: Vector3): Vector3;
  getLength(): number;
  getLengths(divisions?: number): number[];
  updateArcLengths(): void;
  getUtoTmapping(u: number, distance?: number): number;
}

export interface LineCurve3 extends Curve3 {
  v1: Vector3;
  v2: Vector3;
}

export const LineCurve3 = curves.LineCurve3 as {
  new (v1?: Vector3, v2?: Vector3): LineCurve3;
};

export interface QuadraticBezierCurve3 extends Curve3 {
  v0: Vector3;
  v1: Vector3;
  v2: Vector3;
}

export const QuadraticBezierCurve3 = curves.QuadraticBezierCurve3 as {
  new (v0?: Vector3, v1?: Vector3, v2?: Vector3): QuadraticBezierCurve3;
};

export interface CubicBezierCurve3 extends Curve3 {
  v0: Vector3;
  v1: Vector3;
  v2: Vector3;
  v3: Vector3;
}

export const CubicBezierCurve3 = curves.CubicBezierCurve3 as {
  new (v0?: Vector3, v1?: Vector3, v2?: Vector3, v3?: Vector3): CubicBezierCurve3;
};
export const Curve = curves.Curve as { new (): Curve };

export interface EllipseCurve extends Curve {
  aX: number;
  aY: number;
  xRadius: number;
  yRadius: number;
  aStartAngle: number;
  aEndAngle: number;
  aRotation: number;
  aClockwise: boolean;
}

export const EllipseCurve = curves.EllipseCurve as {
  new (
    x?: number,
    y?: number,
    rx?: number,
    ry?: number,
    start?: number,
    end?: number,
    clockwise?: boolean,
    rotation?: number
  ): EllipseCurve;
};
export const ArcCurve = curves.ArcCurve as {
  new (
    x?: number,
    y?: number,
    radius?: number,
    start?: number,
    end?: number,
    clockwise?: boolean
  ): EllipseCurve;
};

export interface SplineCurve extends Curve {
  points: Vector2[];
}

export const SplineCurve = curves.SplineCurve as {
  new (points?: Vector2[]): SplineCurve;
};

export interface CatmullRomCurve3 extends Curve3 {
  points: Vector3[];
  closed: boolean;
  curveType: string;
  tension: number;
}

export const CatmullRomCurve3 = curves.CatmullRomCurve3 as {
  new (
    points?: Vector3[],
    closed?: boolean,
    curveType?: string,
    tension?: number
  ): CatmullRomCurve3;
};

export interface CurvePath extends Curve {
  curves: Curve[];
  autoClose: boolean;
  add(curve: Curve): void;
  closePath(): void;
  getCurveLengths(): number[];
}

export const CurvePath = curves.CurvePath as { new (): CurvePath };

export interface Path extends CurvePath {
  setFromPoints(points: Vector2[]): this;
  splineThru(points: Vector2[]): this;
  arc(
    x: number,
    y: number,
    radius: number,
    start: number,
    end: number,
    clockwise?: boolean
  ): this;
  absarc(
    x: number,
    y: number,
    radius: number,
    start: number,
    end: number,
    clockwise?: boolean
  ): this;
  ellipse(
    x: number,
    y: number,
    rx: number,
    ry: number,
    start: number,
    end: number,
    clockwise?: boolean,
    rotation?: number
  ): this;
  absellipse(
    x: number,
    y: number,
    rx: number,
    ry: number,
    start: number,
    end: number,
    clockwise?: boolean,
    rotation?: number
  ): this;
  currentPoint: Vector2;
  moveTo(x: number, y: number): this;
  lineTo(x: number, y: number): this;
  quadraticCurveTo(a: number, b: number, x: number, y: number): this;
  bezierCurveTo(a: number, b: number, c: number, d: number, x: number, y: number): this;
}

export const Path = curves.Path as { new (points?: Vector2[]): Path };

export interface Shape extends Path {
  clone(): this;
  copy(source: this): this;
  fromJSON(data: Record<string, any>): this;
  readonly uuid: string;
  holes: Path[];
  getPointsHoles(divisions?: number): Vector2[][];
  extractPoints(divisions?: number): { shape: Vector2[]; holes: Vector2[][] };
}

export const Shape = curves.Shape as { new (points?: Vector2[]): Shape };

export interface ShapePath {
  color: Color;
  toShapes(isCCW?: boolean): Shape[];
  splineThru(points: Vector2[]): ShapePath;
  subPaths: Path[];
  currentPath: Path | null;
  moveTo(x: number, y: number): ShapePath;
  lineTo(x: number, y: number): ShapePath;
  quadraticCurveTo(a: number, b: number, x: number, y: number): ShapePath;
  bezierCurveTo(
    a: number,
    b: number,
    c: number,
    d: number,
    x: number,
    y: number
  ): ShapePath;
}

export const ShapePath = curves.ShapePath as { new (): ShapePath };

import { three_materials } from "./materials.c";

const materials: any = three_materials();
materials.elements = {
  MeshBasicMaterial: three_basic,
  MeshStandardMaterial: three_standard,
  MeshLambertMaterial: three_lambert,
  Euler
};
export type ColorRepresentation = number | string | Color;

interface ColorHSL {
  h: number;
  s: number;
  l: number;
}

interface ColorRGB {
  r: number;
  g: number;
  b: number;
}

export interface Color {
  setStyle(style: string, space?: string): Color;
  setColorName(name: string, space?: string): Color;
  getStyle(space?: string): string;
  setHSL(h: number, s: number, l: number, space?: string): Color;
  getHSL<T extends ColorHSL>(target: T, space?: string): T;
  getRGB<T extends ColorRGB>(target: T, space?: string): T;
  offsetHSL(h: number, s: number, l: number): Color;
  lerpHSL(other: Color, t: number): Color;
  addColors(a: ColorRGB, b: ColorRGB): Color;
  addScalar(s: number): Color;
  lerpColors(a: ColorRGB, b: ColorRGB, t: number): Color;
  copySRGBToLinear(other: ColorRGB): Color;
  copyLinearToSRGB(other: ColorRGB): Color;
  applyMatrix3(matrix: Matrix3Elements): Color;
  fromBufferAttribute(attribute: AttributeReader, index: number): Color;
  setFromVector3(v: Point3): Color;
  toJSON(): number;
  r: number;
  g: number;
  b: number;
  isColor: boolean;
  set(value: string | number | Color, g?: number, b?: number): Color;
  setHex(value: number, space?: string): Color;
  setScalar(value: number): Color;
  setRGB(r: number, g: number, b: number, space?: string): Color;
  clone(): Color;
  copy(other: Color): Color;
  getHex(space?: string): number;
  getHexString(space?: string): string;
  convertSRGBToLinear(): Color;
  convertLinearToSRGB(): Color;
  add(other: Color): Color;
  sub(other: Color): Color;
  multiply(other: Color): Color;
  multiplyScalar(s: number): Color;
  lerp(other: Color, t: number): Color;
  toArray(array?: number[], offset?: number): number[];
  fromArray(array: number[], offset?: number): Color;
  equals(other: Color): boolean;
}

export const Color = materials.Color as {
  NAMES: Record<string, number>;
  new (value?: ColorRepresentation, g?: number, b?: number): Color;
};

curves.Color = Color;

export interface ColorSpaceDefinition {
  primaries: number[];
  whitePoint: number[];
  transfer: string;
  toXYZ: Matrix3;
  fromXYZ: Matrix3;
  luminanceCoefficients: number[];
  workingColorSpaceConfig?: { unpackColorSpace: string };
  outputColorSpaceConfig?: {
    drawingBufferColorSpace: string;
    toneMappingMode?: string;
  };
}

export const ColorManagement = materials.ColorManagement as {
  spaces: Record<string, ColorSpaceDefinition>;
  define(spaces: Record<string, ColorSpaceDefinition>): void;
  getPrimaries(space: string): number[];
  getTransfer(space: string): string;
  getToneMappingMode(space: string): string;
  getLuminanceCoefficients(target: Vector3, space?: string): Vector3;
  toWorkingColorSpace(value: Color, space: string): Color;
  fromWorkingColorSpace(value: Color, space: string): Color;
  enabled: boolean;
  workingColorSpace: string;
  convert(c: Color, source: string, target: string): Color;
  colorSpaceToWorking(c: Color, source: string): Color;
  workingToColorSpace(c: Color, target: string): Color;
};

export interface Fog {
  readonly isFog: boolean;
  toJSON(): { type: string; name: string; color: number; near: number; far: number };
  color: Color;
  name: string;
  near: number;
  far: number;
  clone(): Fog;
}

export const Fog = materials.Fog as {
  new (color: ColorRepresentation, near?: number, far?: number): Fog;
};

export interface FogExp2 {
  readonly isFogExp2: boolean;
  toJSON(): { type: string; name: string; color: number; density: number };
  color: Color;
  name: string;
  density: number;
  clone(): FogExp2;
}

export const FogExp2 = materials.FogExp2 as {
  new (color: ColorRepresentation, density?: number): FogExp2;
};

export interface Uniform {
  value: any;
  clone(): Uniform;
}

export const Uniform = materials.Uniform as { new (value: any): Uniform };

export interface UniformsGroup extends EventDispatcher {
  readonly id: number;
  readonly isUniformsGroup: boolean;
  name: string;
  usage: number;
  uniforms: Uniform[];
  setName(name: string): UniformsGroup;
  setUsage(usage: number): UniformsGroup;
  add(item: Uniform): UniformsGroup;
  remove(item: Uniform): UniformsGroup;
  clone(): UniformsGroup;
  copy(source: UniformsGroup): UniformsGroup;
  dispose(): void;
}

export const UniformsGroup = materials.UniformsGroup as { new (): UniformsGroup };
export const UniformsUtils = materials.UniformsUtils as {
  clone(source: Record<string, any>): Record<string, any>;
  merge(groups: Record<string, any>[]): Record<string, any>;
};

export interface ShaderUniform {
  value: any;
  properties?: Record<string, unknown>;
}

export const UniformsLib = materials.UniformsLib as {
  common: Record<string, ShaderUniform>;
  specularmap: Record<string, ShaderUniform>;
  envmap: Record<string, ShaderUniform>;
  aomap: Record<string, ShaderUniform>;
  lightmap: Record<string, ShaderUniform>;
  bumpmap: Record<string, ShaderUniform>;
  normalmap: Record<string, ShaderUniform>;
  displacementmap: Record<string, ShaderUniform>;
  emissivemap: Record<string, ShaderUniform>;
  metalnessmap: Record<string, ShaderUniform>;
  roughnessmap: Record<string, ShaderUniform>;
  gradientmap: Record<string, ShaderUniform>;
  fog: Record<string, ShaderUniform>;
  lights: Record<string, ShaderUniform>;
  points: Record<string, ShaderUniform>;
  sprite: Record<string, ShaderUniform>;
};

export interface MaterialProperties extends EventDispatcher {
  toJSON(meta?: any): any;
  customProgramCacheKey(): string;
  onBeforeCompile(shader: any, renderer: any): void;
  onBeforeRender(...args: any[]): void;
  readonly id: number;
  readonly uuid: string;
  readonly isMaterial: boolean;
  readonly version: number;
  needsUpdate: boolean;
  userData: Record<string, any>;
  alphaHash: boolean;
  alphaToCoverage: boolean;
  premultipliedAlpha: boolean;
  allowOverride: boolean;
  forceSinglePass: boolean;
  blendColor: Color;
  blendAlpha: number;
  blendSrc: number;
  blendDst: number;
  blendEquation: number;
  blendSrcAlpha: number | null;
  blendDstAlpha: number | null;
  blendEquationAlpha: number | null;
  colorWrite: boolean;
  depthFunc: number;
  stencilWrite: boolean;
  stencilWriteMask: number;
  stencilFunc: number;
  stencilRef: number;
  stencilFuncMask: number;
  stencilFail: number;
  stencilZFail: number;
  stencilZPass: number;
  clipIntersection: boolean;
  clipShadows: boolean;
  clippingPlanes: Plane[] | null;
  shadowSide: number | null;
  precision: string | null;
  polygonOffset: boolean;
  polygonOffsetFactor: number;
  polygonOffsetUnits: number;
  dithering: boolean;
  name: string;
  type: string;
  visible: boolean;
  side: number;
  transparent: boolean;
  opacity: number;
  depthTest: boolean;
  depthWrite: boolean;
  alphaTest: number;
  vertexColors: boolean;
  blending: number;
  toneMapped: boolean;
  setValues(params: Record<string, any>): void;
  copy(source: MaterialProperties): MaterialProperties;
  dispose(): void;
}

export interface Material extends MaterialProperties {
  clone(): Material;
}

export const Material = materials.Material as { new (): Material };

interface MeshSurface extends MaterialProperties, Element {
  color: Color;
  map: MeshMap;
  alphaMap: Texture | null;
  aoMap: Texture | null;
  lightMap: Texture | null;
  envMap: Texture | null;
  envMapRotation: Euler;
  aoMapIntensity: number;
  lightMapIntensity: number;
  fog: boolean;
  wireframe: boolean;
  wireframeLinewidth: number;
  wireframeLinecap: string;
  wireframeLinejoin: string;
  copy(source: MaterialProperties): this;
  clone(): this;
}

interface LitMeshSurface extends MeshSurface {
  emissive: Color;
  emissiveIntensity: number;
  emissiveMap: Texture | null;
  normalMap: Texture | null;
  normalScale: Vector2;
  normalMapType: number;
  bumpMap: Texture | null;
  bumpScale: number;
  displacementMap: Texture | null;
  displacementScale: number;
  displacementBias: number;
  flatShading: boolean;
}

interface ReflectedSurface {
  specularMap: Texture | null;
  reflectivity: number;
  refractionRatio: number;
  combine: number;
}

export interface MeshBasicMaterial extends MeshSurface, ReflectedSurface {
  readonly isMeshBasicMaterial: boolean;
}

export interface MeshLambertMaterial extends LitMeshSurface, ReflectedSurface {
  readonly isMeshLambertMaterial: boolean;
}

export interface MeshStandardMaterial extends LitMeshSurface {
  readonly isMeshStandardMaterial: boolean;
  defines: Record<string, string>;
  envMapIntensity: number;
  metalnessMap: Texture | null;
  roughnessMap: Texture | null;
  metalness: number;
  roughness: number;
}

export const MeshBasicMaterial = materials.MeshBasicMaterial as {
  new (options?: MaterialParameters): MeshBasicMaterial;
};
export const MeshStandardMaterial = materials.MeshStandardMaterial as {
  new (options?: MaterialParameters): MeshStandardMaterial;
};
export const MeshLambertMaterial = materials.MeshLambertMaterial as {
  new (options?: MaterialParameters): MeshLambertMaterial;
};

export interface MeshPhongMaterial extends MaterialProperties {
  envMapRotation: Euler;
  readonly isMeshPhongMaterial: boolean;
  displacementMap: Texture | null;
  displacementBias: number;
  displacementScale: number;
  map: Texture | null;
  alphaMap: Texture | null;
  normalMap: Texture | null;
  bumpMap: Texture | null;
  normalMapType: number;
  bumpScale: number;
  normalScale: Vector2;
  wireframeLinewidth: number;
  aoMap: Texture | null;
  emissiveMap: Texture | null;
  lightMap: Texture | null;
  aoMapIntensity: number;
  lightMapIntensity: number;
  wireframeLinecap: string;
  wireframeLinejoin: string;
  fog: boolean;
  specularMap: Texture | null;
  envMap: Texture | null;
  combine: number;
  reflectivity: number;
  refractionRatio: number;
  flatShading: boolean;
  color: Color;
  specular: Color;
  shininess: number;
  emissive: Color;
  emissiveIntensity: number;
  wireframe: boolean;
  clone(): MeshPhongMaterial;
}

export const MeshPhongMaterial = materials.MeshPhongMaterial as {
  new (options?: Record<string, any>): MeshPhongMaterial;
};

export interface MeshPhysicalMaterial extends MaterialProperties {
  readonly isMeshPhysicalMaterial: boolean;
  displacementMap: Texture | null;
  displacementBias: number;
  displacementScale: number;
  map: Texture | null;
  alphaMap: Texture | null;
  normalMap: Texture | null;
  bumpMap: Texture | null;
  normalMapType: number;
  bumpScale: number;
  normalScale: Vector2;
  wireframe: boolean;
  wireframeLinewidth: number;
  aoMap: Texture | null;
  emissiveMap: Texture | null;
  lightMap: Texture | null;
  aoMapIntensity: number;
  lightMapIntensity: number;
  emissiveIntensity: number;
  wireframeLinecap: string;
  wireframeLinejoin: string;
  emissive: Color;
  fog: boolean;
  anisotropyMap: Texture | null;
  clearcoatMap: Texture | null;
  clearcoatNormalMap: Texture | null;
  clearcoatRoughnessMap: Texture | null;
  iridescenceMap: Texture | null;
  iridescenceThicknessMap: Texture | null;
  sheenColorMap: Texture | null;
  sheenRoughnessMap: Texture | null;
  specularColorMap: Texture | null;
  specularIntensityMap: Texture | null;
  thicknessMap: Texture | null;
  transmissionMap: Texture | null;
  envMap: Texture | null;
  metalnessMap: Texture | null;
  roughnessMap: Texture | null;
  defines: Record<string, string>;
  anisotropy: number;
  anisotropyRotation: number;
  dispersion: number;
  sheen: number;
  sheenRoughness: number;
  sheenColor: Color;
  specularColor: Color;
  reflectivity: number;
  iridescence: number;
  iridescenceIOR: number;
  iridescenceThicknessRange: number[];
  attenuationColor: Color;
  attenuationDistance: number;
  color: Color;
  roughness: number;
  metalness: number;
  ior: number;
  clearcoat: number;
  clearcoatRoughness: number;
  clearcoatNormalScale: Vector2;
  transmission: number;
  thickness: number;
  specularIntensity: number;
  clone(): MeshPhysicalMaterial;
}

export const MeshPhysicalMaterial = materials.MeshPhysicalMaterial as {
  new (options?: Record<string, any>): MeshPhysicalMaterial;
};

export interface MeshDepthMaterial extends MaterialProperties {
  readonly isMeshDepthMaterial: boolean;
  displacementMap: Texture | null;
  map: Texture | null;
  alphaMap: Texture | null;
  wireframeLinewidth: number;
  depthPacking: number;
  displacementScale: number;
  displacementBias: number;
  wireframe: boolean;
  clone(): MeshDepthMaterial;
}

export const MeshDepthMaterial = materials.MeshDepthMaterial as {
  new (options?: Record<string, any>): MeshDepthMaterial;
};

export interface MeshDistanceMaterial extends MaterialProperties {
  readonly isMeshDistanceMaterial: boolean;
  displacementMap: Texture | null;
  map: Texture | null;
  alphaMap: Texture | null;
  displacementScale: number;
  displacementBias: number;
  clone(): MeshDistanceMaterial;
}

export const MeshDistanceMaterial = materials.MeshDistanceMaterial as {
  new (options?: Record<string, any>): MeshDistanceMaterial;
};

export interface MeshMatcapMaterial extends MaterialProperties {
  readonly isMeshMatcapMaterial: boolean;
  displacementMap: Texture | null;
  displacementBias: number;
  displacementScale: number;
  map: Texture | null;
  alphaMap: Texture | null;
  normalMap: Texture | null;
  bumpMap: Texture | null;
  normalMapType: number;
  matcap: Texture | null;
  fog: boolean;
  defines: Record<string, string>;
  color: Color;
  bumpScale: number;
  normalScale: Vector2;
  flatShading: boolean;
  clone(): MeshMatcapMaterial;
}

export const MeshMatcapMaterial = materials.MeshMatcapMaterial as {
  new (options?: Record<string, any>): MeshMatcapMaterial;
};

export interface MeshNormalMaterial extends MaterialProperties {
  readonly isMeshNormalMaterial: boolean;
  displacementMap: Texture | null;
  displacementBias: number;
  displacementScale: number;
  normalMap: Texture | null;
  bumpMap: Texture | null;
  normalMapType: number;
  wireframeLinewidth: number;
  bumpScale: number;
  normalScale: Vector2;
  flatShading: boolean;
  wireframe: boolean;
  clone(): MeshNormalMaterial;
}

export const MeshNormalMaterial = materials.MeshNormalMaterial as {
  new (options?: Record<string, any>): MeshNormalMaterial;
};

export interface MeshToonMaterial extends MaterialProperties {
  readonly isMeshToonMaterial: boolean;
  displacementMap: Texture | null;
  displacementBias: number;
  displacementScale: number;
  map: Texture | null;
  alphaMap: Texture | null;
  normalMap: Texture | null;
  bumpMap: Texture | null;
  normalMapType: number;
  bumpScale: number;
  normalScale: Vector2;
  wireframeLinewidth: number;
  aoMap: Texture | null;
  emissiveMap: Texture | null;
  lightMap: Texture | null;
  aoMapIntensity: number;
  lightMapIntensity: number;
  wireframeLinecap: string;
  wireframeLinejoin: string;
  fog: boolean;
  gradientMap: Texture | null;
  defines: Record<string, string>;
  color: Color;
  emissive: Color;
  emissiveIntensity: number;
  wireframe: boolean;
  clone(): MeshToonMaterial;
}

export const MeshToonMaterial = materials.MeshToonMaterial as {
  new (options?: Record<string, any>): MeshToonMaterial;
};

export interface LineBasicMaterial extends MaterialProperties {
  readonly isLineBasicMaterial: boolean;
  map: Texture | null;
  fog: boolean;
  color: Color;
  linewidth: number;
  linecap: string;
  linejoin: string;
  clone(): LineBasicMaterial;
}

export const LineBasicMaterial = materials.LineBasicMaterial as {
  new (options?: Record<string, any>): LineBasicMaterial;
};

export interface LineDashedMaterial extends MaterialProperties {
  readonly isLineDashedMaterial: boolean;
  map: Texture | null;
  fog: boolean;
  linecap: string;
  linejoin: string;
  color: Color;
  linewidth: number;
  scale: number;
  dashSize: number;
  gapSize: number;
  clone(): LineDashedMaterial;
}

export const LineDashedMaterial = materials.LineDashedMaterial as {
  new (options?: Record<string, any>): LineDashedMaterial;
};

export interface PointsMaterial extends MaterialProperties {
  readonly isPointsMaterial: boolean;
  fog: boolean;
  alphaMap: Texture | null;
  map: Texture | null;
  color: Color;
  size: number;
  sizeAttenuation: boolean;
  clone(): PointsMaterial;
}

export const PointsMaterial = materials.PointsMaterial as {
  new (options?: Record<string, any>): PointsMaterial;
};

export interface ShadowMaterial extends MaterialProperties {
  readonly isShadowMaterial: boolean;
  color: Color;
  fog: boolean;
  clone(): ShadowMaterial;
}

export const ShadowMaterial = materials.ShadowMaterial as {
  new (options?: Record<string, any>): ShadowMaterial;
};

export interface SpriteMaterial extends MaterialProperties {
  readonly isSpriteMaterial: boolean;
  map: Texture | null;
  fog: boolean;
  alphaMap: Texture | null;
  color: Color;
  rotation: number;
  sizeAttenuation: boolean;
  clone(): SpriteMaterial;
}

export const SpriteMaterial = materials.SpriteMaterial as {
  new (options?: Record<string, any>): SpriteMaterial;
};

export interface ShaderMaterial extends MaterialProperties {
  readonly isShaderMaterial: boolean;
  clipping: boolean;
  uniformsNeedUpdate: boolean;
  linewidth: number;
  wireframeLinewidth: number;
  uniformsGroups: UniformsGroup[];
  extensions: { clipCullDistance: boolean; multiDraw: boolean };
  defaultAttributeValues: Record<string, number[]>;
  index0AttributeName: string | undefined;
  glslVersion: string | null;
  uniforms: Record<string, any>;
  vertexShader: string;
  fragmentShader: string;
  lights: boolean;
  fog: boolean;
  wireframe: boolean;
  defines: Record<string, any>;
  clone(): ShaderMaterial;
}

export const ShaderMaterial = materials.ShaderMaterial as {
  new (options?: Record<string, any>): ShaderMaterial;
};
export const RawShaderMaterial = materials.RawShaderMaterial as {
  new (options?: Record<string, any>): ShaderMaterial;
};

import { three_textures } from "./textures.c";

const textures: any = three_textures();

export interface Source {
  readonly id: number;
  readonly isSource: boolean;
  uuid: string;
  needsUpdate: boolean;
  data: any;
  dataReady: boolean;
  version: number;
  getSize(target: Vector3): Vector3;
  toJSON(): any;
}

export const Source = textures.Source as { new (data?: any): Source };

export interface Texture extends EventDispatcher {
  toJSON(meta?: any): Record<string, any>;
  readonly width: number;
  readonly height: number;
  readonly depth: number;
  readonly id: number;
  readonly isTexture: boolean;
  uuid: string;
  needsUpdate: boolean;
  needsPMREMUpdate: boolean;
  pmremVersion: number;
  premultiplyAlpha: boolean;
  matrixAutoUpdate: boolean;
  isArrayTexture: boolean;
  isRenderTargetTexture: boolean;
  renderTarget: RenderTarget | null;
  internalFormat: string | null;
  userData: Record<string, any>;
  onUpdate: ((texture: Texture) => void) | null;
  name: string;
  source: Source;
  image: any;
  mapping: number;
  wrapS: number;
  wrapT: number;
  magFilter: number;
  minFilter: number;
  format: number;
  type: number;
  anisotropy: number;
  colorSpace: string;
  offset: Vector2;
  repeat: Vector2;
  center: Vector2;
  rotation: number;
  matrix: Matrix3;
  flipY: boolean;
  generateMipmaps: boolean;
  unpackAlignment: number;
  version: number;
  channel: number;
  mipmaps: any[];
  updateRanges: { start: number; count: number }[];
  updateMatrix(): void;
  transformUv(uv: Vector2): Vector2;
  copy(source: Texture): Texture;
  clone(): Texture;
  dispose(): void;
  setValues(values: Record<string, any>): void;
  addUpdateRange(start: number, count: number): void;
  clearUpdateRanges(): void;
}

export interface LayeredTexture extends Texture {
  wrapR: number;
  layerUpdates: { size: number; has(layer: number): boolean };
  addLayerUpdate(layer: number): void;
  clearLayerUpdates(): void;
}

export interface VolumeTexture extends Texture {
  wrapR: number;
}

export interface CubeTexture extends Texture {
  images: any[];
}

export interface DepthTexture extends Texture {
  image: { width: number; height: number; depth: number };
  source: Source;
  renderTarget: RenderTarget | null;
  clone(): DepthTexture;
  copy(source: DepthTexture): DepthTexture;
  compareFunction: number | null;
}

export interface ExternalTexture extends Texture {
  sourceTexture: any;
}

export interface VideoTexture extends Texture {
  update(): void;
}

export interface VideoFrameTexture extends VideoTexture {
  setFrame(frame: any): void;
}

export interface RenderTarget extends EventDispatcher {
  readonly isRenderTarget: boolean;
  resolveDepthBuffer: boolean;
  resolveStencilBuffer: boolean;
  multiview: boolean;
  depthTexture: DepthTexture | null;
  copy(source: RenderTarget): RenderTarget;
  clone(): RenderTarget;
  width: number;
  height: number;
  depth: number;
  viewport: Vector4;
  scissor: Vector4;
  scissorTest: boolean;
  texture: Texture;
  textures: Texture[];
  depthBuffer: boolean;
  stencilBuffer: boolean;
  samples: number;
  setSize(width: number, height: number, depth?: number): void;
  dispose(): void;
}

export const ImageUtils = textures.ImageUtils as {
  getDataURL(
    image: { src: string } | { toDataURL(type: string): string },
    type?: string
  ): string;
  sRGBToLinear(image: { width: number; height: number; data: number[] }): {
    width: number;
    height: number;
    data: number[];
  };
};
export const TextureUtils = textures.TextureUtils as {
  contain(texture: Texture, aspect: number): Texture;
  cover(texture: Texture, aspect: number): Texture;
  fill(texture: Texture): Texture;
  getByteLength(width: number, height: number, format: number, type: number): number;
};
export const Texture = textures.Texture as {
  DEFAULT_IMAGE: null;
  DEFAULT_MAPPING: number;
  DEFAULT_ANISOTROPY: number;
  new (
    image?: any,
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    format?: number,
    type?: number,
    anisotropy?: number,
    colorSpace?: string
  ): Texture;
};
export const CanvasTexture = textures.CanvasTexture as {
  new (
    canvas: any,
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    format?: number,
    type?: number,
    anisotropy?: number,
    colorSpace?: string
  ): Texture;
};
export const DataTexture = textures.DataTexture as {
  new (
    data?: any,
    width?: number,
    height?: number,
    format?: number,
    type?: number,
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    anisotropy?: number,
    colorSpace?: string
  ): Texture;
};
export const DataArrayTexture = textures.DataArrayTexture as {
  new (data?: any, width?: number, height?: number, depth?: number): LayeredTexture;
};
export const Data3DTexture = textures.Data3DTexture as {
  new (data?: any, width?: number, height?: number, depth?: number): VolumeTexture;
};
export const CubeTexture = textures.CubeTexture as {
  new (
    images?: any[],
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    format?: number,
    type?: number,
    anisotropy?: number,
    colorSpace?: string
  ): CubeTexture;
};
export const CompressedTexture = textures.CompressedTexture as {
  new (
    mipmaps: any[],
    width: number,
    height: number,
    format?: number,
    type?: number,
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    anisotropy?: number,
    colorSpace?: string
  ): Texture;
};
export const CompressedArrayTexture = textures.CompressedArrayTexture as {
  new (
    mipmaps: any[],
    width: number,
    height: number,
    depth: number,
    format?: number,
    type?: number
  ): LayeredTexture;
};
export const CompressedCubeTexture = textures.CompressedCubeTexture as {
  new (images: any[], format?: number, type?: number): Texture;
};
export const DepthTexture = textures.DepthTexture as {
  new (
    width: number,
    height: number,
    type?: number,
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    anisotropy?: number,
    format?: number,
    depth?: number
  ): DepthTexture;
};
export const ExternalTexture = textures.ExternalTexture as {
  new (sourceTexture?: any): ExternalTexture;
};
export const FramebufferTexture = textures.FramebufferTexture as {
  new (width: number, height: number): Texture;
};
export const VideoTexture = textures.VideoTexture as {
  new (
    video: any,
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    format?: number,
    type?: number,
    anisotropy?: number,
    colorSpace?: string
  ): VideoTexture;
};
export const VideoFrameTexture = textures.VideoFrameTexture as {
  new (
    mapping?: number,
    wrapS?: number,
    wrapT?: number,
    magFilter?: number,
    minFilter?: number,
    format?: number,
    type?: number,
    anisotropy?: number,
    colorSpace?: string
  ): VideoFrameTexture;
};
export const RenderTarget = textures.RenderTarget as {
  new (width?: number, height?: number, options?: Record<string, any>): RenderTarget;
};
export const RenderTarget3D = textures.RenderTarget3D as {
  new (
    width?: number,
    height?: number,
    depth?: number,
    options?: Record<string, any>
  ): RenderTarget;
};
export const WebGLRenderTarget = textures.WebGLRenderTarget as {
  new (width?: number, height?: number, options?: Record<string, any>): RenderTarget;
};
export const WebGL3DRenderTarget = textures.WebGL3DRenderTarget as {
  new (
    width?: number,
    height?: number,
    depth?: number,
    options?: Record<string, any>
  ): RenderTarget;
};
export const WebGLArrayRenderTarget = textures.WebGLArrayRenderTarget as {
  new (
    width?: number,
    height?: number,
    depth?: number,
    options?: Record<string, any>
  ): RenderTarget;
};
export const WebGLCubeRenderTarget = textures.WebGLCubeRenderTarget as {
  new (
    size?: number,
    options?: Record<string, any>
  ): RenderTarget & {
    fromEquirectangularTexture(renderer: WebGLRenderer, texture: Texture): RenderTarget;
    clear(
      renderer: WebGLRenderer,
      color?: boolean,
      depth?: boolean,
      stencil?: boolean
    ): void;
  };
};

import { three_spatial } from "./spatial.c";

const spatial: any = three_spatial();
numerics.Triangle = spatial.Triangle;

export interface Box2 {
  set(min: Vector2, max: Vector2): Box2;
  copy(box: Box2): Box2;
  equals(box: Box2): boolean;
  containsBox(box: Box2): boolean;
  setFromCenterAndSize(center: Vector2, size: Vector2): Box2;
  expandByVector(vector: Vector2): Box2;
  expandByScalar(scalar: number): Box2;
  getParameter(point: Vector2, target: Vector2): Vector2;
  union(box: Box2): Box2;
  intersect(box: Box2): Box2;
  min: Vector2;
  max: Vector2;
  makeEmpty(): Box2;
  setFromPoints(points: Vector2[]): Box2;
  expandByPoint(point: Vector2): Box2;
  isEmpty(): boolean;
  getCenter(target: Vector2): Vector2;
  getSize(target: Vector2): Vector2;
  intersectsBox(box: Box2): boolean;
  translate(offset: Vector2): Box2;
  clone(): Box2;
  containsPoint(point: Vector2): boolean;
  clampPoint(point: Vector2, target: Vector2): Vector2;
  distanceToPoint(point: Vector2): number;
}

export const Box2 = spatial.Box2 as { new (min?: Vector2, max?: Vector2): Box2 };

interface Point3 {
  x: number;
  y: number;
  z: number;
}

interface SphereBounds {
  center: Point3;
  radius: number;
}

interface PlaneBounds {
  normal: Point3;
  constant: number;
}

interface SphereTarget extends SphereBounds {
  makeEmpty(): SphereTarget;
}

interface BoxTarget {
  makeEmpty(): BoxTarget;
  set(min: Vector3, max: Vector3): BoxTarget;
  expandByScalar(scalar: number): BoxTarget;
}

interface ObjectBoundsSource {
  readonly isObject3D: boolean;
  readonly matrixWorld: Matrix4Elements;
  updateWorldMatrix(updateParents: boolean, updateChildren: boolean): void;
}

export interface Box3 {
  intersectsTriangle(triangle: TriangleValues): boolean;
  setFromObject(object: ObjectBoundsSource, precise?: boolean): Box3;
  expandByObject(object: ObjectBoundsSource, precise?: boolean): Box3;
  setFromArray(values: ArrayLike<number>): Box3;
  setFromBufferAttribute(attribute: AttributeReader & { count: number }): Box3;
  applyMatrix4(matrix: Matrix4Elements): Box3;
  getBoundingSphere<T extends SphereTarget>(target: T): T;
  intersectsSphere(sphere: SphereBounds): boolean;
  intersectsPlane(plane: PlaneBounds): boolean;
  toJSON(): { min: number[]; max: number[] };
  fromJSON(data: { min: number[]; max: number[] }): Box3;
  set(min: Vector3, max: Vector3): Box3;
  copy(box: Box3): Box3;
  equals(box: Box3): boolean;
  containsBox(box: Box3): boolean;
  setFromCenterAndSize(center: Vector3, size: Vector3): Box3;
  expandByVector(vector: Vector3): Box3;
  expandByScalar(scalar: number): Box3;
  getParameter(point: Vector3, target: Vector3): Vector3;
  union(box: Box3): Box3;
  intersect(box: Box3): Box3;
  min: Vector3;
  max: Vector3;
  makeEmpty(): Box3;
  setFromPoints(points: Vector3[]): Box3;
  expandByPoint(point: Vector3): Box3;
  isEmpty(): boolean;
  getCenter(target: Vector3): Vector3;
  getSize(target: Vector3): Vector3;
  intersectsBox(box: Box3): boolean;
  translate(offset: Vector3): Box3;
  clone(): Box3;
  containsPoint(point: Vector3): boolean;
  clampPoint(point: Vector3, target: Vector3): Vector3;
  distanceToPoint(point: Vector3): number;
}

export const Box3 = spatial.Box3 as { new (min?: Vector3, max?: Vector3): Box3 };

export interface Line3 {
  distanceSqToLine3(line: Line3, c1?: Vector3, c2?: Vector3): number;
  set(start: Vector3, end: Vector3): Line3;
  copy(line: Line3): Line3;
  clone(): Line3;
  equals(line: Line3): boolean;
  applyMatrix4(matrix: Matrix4): Line3;
  start: Vector3;
  end: Vector3;
  distance(): number;
  distanceSq(): number;
  delta(target: Vector3): Vector3;
  getCenter(target: Vector3): Vector3;
  at(t: number, target: Vector3): Vector3;
  closestPointToPointParameter(point: Vector3, clamp: boolean): number;
  closestPointToPoint(point: Vector3, clamp: boolean, target: Vector3): Vector3;
}

export const Line3 = spatial.Line3 as { new (start?: Vector3, end?: Vector3): Line3 };

export interface Plane {
  set(normal: Vector3, constant: number): Plane;
  setComponents(x: number, y: number, z: number, w: number): Plane;
  setFromCoplanarPoints(a: Vector3, b: Vector3, c: Vector3): Plane;
  equals(plane: PlaneBounds): boolean;
  distanceToSphere(sphere: SphereBounds): number;
  intersectsLine(line: { start: Point3; end: Point3 }): boolean;
  intersectsBox(box: { intersectsPlane(plane: PlaneBounds): boolean }): boolean;
  intersectsSphere(sphere: { intersectsPlane(plane: Plane): boolean }): boolean;
  applyMatrix4(matrix: Matrix4Elements, normalMatrix?: Matrix3Elements): Plane;
  copy(source: Plane): Plane;
  clone(): Plane;
  normal: Vector3;
  constant: number;
  normalize(): Plane;
  negate(): Plane;
  setFromNormalAndCoplanarPoint(normal: Vector3, point: Vector3): Plane;
  translate(offset: Vector3): Plane;
  coplanarPoint(target: Vector3): Vector3;
  distanceToPoint(p: Vector3): number;
  projectPoint(p: Vector3, target: Vector3): Vector3;
  intersectLine(line: { start: Point3; end: Point3 }, target: Vector3): Vector3 | null;
}

export const Plane = spatial.Plane as {
  new (normal?: Vector3, constant?: number): Plane;
};

export interface Sphere {
  set(center: Vector3, radius: number): Sphere;
  copy(sphere: Sphere): Sphere;
  equals(sphere: Sphere): boolean;
  clone(): Sphere;
  makeEmpty(): Sphere;
  union(sphere: Sphere): Sphere;
  getBoundingBox<T extends BoxTarget>(target: T): T;
  intersectsBox(box: { intersectsSphere(sphere: SphereBounds): boolean }): boolean;
  intersectsPlane(plane: { distanceToPoint(point: Vector3): number }): boolean;
  applyMatrix4(matrix: Matrix4Elements): Sphere;
  toJSON(): { center: number[]; radius: number };
  fromJSON(data: { center: number[]; radius: number }): Sphere;
  center: Vector3;
  radius: number;
  isEmpty(): boolean;
  intersectsSphere(sphere: Sphere): boolean;
  translate(offset: Vector3): Sphere;
  setFromPoints(points: Vector3[], center?: Vector3): Sphere;
  containsPoint(point: Vector3): boolean;
  distanceToPoint(point: Vector3): number;
  clampPoint(point: Vector3, target: Vector3): Vector3;
  expandByPoint(point: Vector3): Sphere;
}

export const Sphere = spatial.Sphere as {
  new (center?: Vector3, radius?: number): Sphere;
};

export interface Ray {
  distanceSqToSegment(
    start: Vector3,
    end: Vector3,
    pointOnRay?: Vector3,
    pointOnSegment?: Vector3
  ): number;
  intersectTriangle(
    a: Vector3,
    b: Vector3,
    c: Vector3,
    backfaceCulling: boolean,
    target: Vector3
  ): Vector3 | null;
  clone(): Ray;
  copy(ray: Ray): Ray;
  equals(ray: Ray): boolean;
  recast(t: number): Ray;
  applyMatrix4(matrix: Matrix4Elements): Ray;
  distanceSqToPoint(point: Vector3): number;
  intersectsBox(box: { min: Point3; max: Point3 }): boolean;
  intersectsPlane(plane: PlaneBounds): boolean;
  intersectsSphere(sphere: SphereBounds): boolean;
  origin: Vector3;
  direction: Vector3;
  set(origin: Vector3, direction: Vector3): Ray;
  lookAt(target: Vector3): Ray;
  at(t: number, target: Vector3): Vector3;
  closestPointToPoint(point: Vector3, target: Vector3): Vector3;
  distanceToPoint(point: Vector3): number;
  distanceToPlane(plane: Plane): number | null;
  intersectPlane(shape: Plane, target: Vector3): Vector3 | null;
  intersectSphere(shape: Sphere, target: Vector3): Vector3 | null;
  intersectBox(box: Box3, target: Vector3): Vector3 | null;
}

export const Ray = spatial.Ray as { new (origin?: Vector3, direction?: Vector3): Ray };

interface TriangleValues {
  a: Point3;
  b: Point3;
  c: Point3;
}

interface PlaneTarget {
  setFromCoplanarPoints(a: Vector3, b: Vector3, c: Vector3): PlaneTarget;
}

export interface Triangle {
  intersectsBox(box: Box3): boolean;
  closestPointToPoint(point: Vector3, target: Vector3): Vector3;
  clone(): Triangle;
  copy(other: TriangleValues): Triangle;
  equals(other: TriangleValues): boolean;
  set(a: Vector3, b: Vector3, c: Vector3): Triangle;
  setFromPointsAndIndices(points: Vector3[], i: number, j: number, k: number): Triangle;
  setFromAttributeAndIndices(
    attribute: AttributeReader,
    i: number,
    j: number,
    k: number
  ): Triangle;
  getPlane<T extends PlaneTarget>(target: T): T;
  isFrontFacing(direction: Vector3): boolean;
  getInterpolation<T extends Vector2 | Vector3 | Vector4>(
    point: Vector3,
    v1: T,
    v2: T,
    v3: T,
    target: T
  ): T | null;
  a: Vector3;
  b: Vector3;
  c: Vector3;
  getArea(): number;
  getNormal(target: Vector3): Vector3;
  getMidpoint(target: Vector3): Vector3;
  containsPoint(point: Vector3): boolean;
  getBarycoord(point: Vector3, target: Vector3): Vector3 | null;
}

export const Triangle = spatial.Triangle as {
  getNormal(a: Vector3, b: Vector3, c: Vector3, target: Vector3): Vector3;
  isFrontFacing(a: Vector3, b: Vector3, c: Vector3, direction: Vector3): boolean;
  containsPoint(point: Vector3, a: Vector3, b: Vector3, c: Vector3): boolean;
  getBarycoord(
    point: Vector3,
    a: Vector3,
    b: Vector3,
    c: Vector3,
    target: Vector3
  ): Vector3 | null;
  getInterpolation<T extends Vector2 | Vector3 | Vector4>(
    point: Vector3,
    a: Vector3,
    b: Vector3,
    c: Vector3,
    v1: T,
    v2: T,
    v3: T,
    target: T
  ): T | null;
  getInterpolatedAttribute<T extends Vector2 | Vector3 | Vector4>(
    attribute: AttributeReader,
    i: number,
    j: number,
    k: number,
    barycoord: Vector3,
    target: T
  ): T;
  new (a?: Vector3, b?: Vector3, c?: Vector3): Triangle;
};

export interface Frustum {
  set(a: Plane, b: Plane, c: Plane, d: Plane, e: Plane, f: Plane): Frustum;
  copy(frustum: Frustum): Frustum;
  clone(): Frustum;
  intersectsObject(object: Object3D): boolean;
  intersectsSprite(sprite: Sprite): boolean;
  planes: Plane[];
  setFromProjectionMatrix(
    matrix: Matrix4,
    coordinateSystem?: number,
    reversedDepth?: boolean
  ): Frustum;
  containsPoint(point: Vector3): boolean;
  intersectsSphere(sphere: Sphere): boolean;
  intersectsBox(box: Box3): boolean;
}

export const Frustum = spatial.Frustum as {
  new (p0?: Plane, p1?: Plane, p2?: Plane, p3?: Plane, p4?: Plane, p5?: Plane): Frustum;
};

export interface FrustumArray {
  coordinateSystem: number;
  clone(): FrustumArray;
  intersectsObject(object: Object3D, cameras: ArrayCamera): boolean;
  intersectsSprite(sprite: Sprite, cameras: ArrayCamera): boolean;
  containsPoint(
    point: Vector3,
    cameras: { cameras: { projectionMatrix: Matrix4; matrixWorldInverse: Matrix4 }[] }
  ): boolean;
  intersectsSphere(
    sphere: Sphere,
    cameras: { cameras: { projectionMatrix: Matrix4; matrixWorldInverse: Matrix4 }[] }
  ): boolean;
  intersectsBox(
    box: Box3,
    cameras: { cameras: { projectionMatrix: Matrix4; matrixWorldInverse: Matrix4 }[] }
  ): boolean;
}

export const FrustumArray = spatial.FrustumArray as { new (): FrustumArray };

export interface Raycaster {
  params: {
    Mesh: {};
    Line: { threshold: number };
    Points: { threshold: number };
    LOD: {};
    Sprite: {};
  };
  setFromXRController(controller: { matrixWorld: Matrix4 }): Raycaster;
  intersectObject(object: Object3D, recursive?: boolean, target?: any[]): any[];
  intersectObjects(objects: Object3D[], recursive?: boolean, target?: any[]): any[];
  camera: Camera | null;
  setFromCamera(position: Vector2, camera: Camera): void;
  ray: Ray;
  near: number;
  far: number;
  layers: Layers;
  set(origin: Vector3, direction: Vector3): void;
}

export const Raycaster = spatial.Raycaster as {
  new (origin?: Vector3, direction?: Vector3, near?: number, far?: number): Raycaster;
};

export interface SphericalHarmonics3 {
  readonly isSphericalHarmonics3: true;
  set(coefficients: Vector3[]): SphericalHarmonics3;
  copy(sh: SphericalHarmonics3): SphericalHarmonics3;
  clone(): SphericalHarmonics3;
  equals(sh: SphericalHarmonics3): boolean;
  add(sh: SphericalHarmonics3): SphericalHarmonics3;
  addScaledSH(sh: SphericalHarmonics3, scale: number): SphericalHarmonics3;
  lerp(sh: SphericalHarmonics3, alpha: number): SphericalHarmonics3;
  coefficients: Vector3[];
  scale(s: number): SphericalHarmonics3;
  zero(): SphericalHarmonics3;
  fromArray(data: number[], offset?: number): SphericalHarmonics3;
  toArray(data?: number[], offset?: number): number[];
  getAt(normal: Vector3, target: Vector3): Vector3;
  getIrradianceAt(normal: Vector3, target: Vector3): Vector3;
}

export const SphericalHarmonics3 = spatial.SphericalHarmonics3 as {
  new (): SphericalHarmonics3;
  getBasisAt(normal: Vector3, basis: number[]): void;
};
import { three_views } from "./objects.c";

const views: any = three_views(SphericalHarmonics3, Color, Vector2);

// Vector projection consumes only matrices. Keep the matrix contract separate
// from the recursive scene tree that also uses vectors for every transform.
interface CameraMatrices {
  readonly isCamera: true;
  matrixWorld: Matrix4Elements;
  matrixWorldInverse: Matrix4Elements;
  projectionMatrix: Matrix4Elements;
  projectionMatrixInverse: Matrix4Elements;
}

export interface Camera extends Object3D {
  copy(source: Camera, recursive?: boolean): this;
  clone(recursive?: boolean): this;
  readonly isCamera: true;
  readonly reversedDepth: boolean;
  matrixWorldInverse: Matrix4;
  projectionMatrix: Matrix4;
  projectionMatrixInverse: Matrix4;
  coordinateSystem: number;
}

export interface ProjectionCamera extends Camera {
  view: {
    enabled: boolean;
    fullWidth: number;
    fullHeight: number;
    offsetX: number;
    offsetY: number;
    width: number;
    height: number;
  } | null;
  near: number;
  far: number;
  zoom: number;
  updateProjectionMatrix(): void;
  setViewOffset(
    width: number,
    height: number,
    x: number,
    y: number,
    viewWidth: number,
    viewHeight: number
  ): void;
  clearViewOffset(): void;
}

export interface PerspectiveCamera extends ProjectionCamera {
  readonly isPerspectiveCamera: true;
  getViewBounds(distance: number, min: Vector2, max: Vector2): void;
  fov: number;
  aspect: number;
  focus: number;
  filmGauge: number;
  filmOffset: number;
  getFocalLength(): number;
  setFocalLength(mm: number): void;
  getFilmWidth(): number;
  getFilmHeight(): number;
  getEffectiveFOV(): number;
  getViewSize(distance: number, target: Vector2): Vector2;
}

export interface OrthographicCamera extends ProjectionCamera {
  readonly isOrthographicCamera: true;
  left: number;
  right: number;
  top: number;
  bottom: number;
}

export interface ArrayCamera extends PerspectiveCamera {
  readonly isArrayCamera: true;
  isMultiViewCamera: boolean;
  cameras: PerspectiveCamera[];
}

export interface StereoCamera {
  type: string;
  aspect: number;
  eyeSep: number;
  cameraL: PerspectiveCamera;
  cameraR: PerspectiveCamera;
  update(camera: PerspectiveCamera): void;
}

export interface CubeCamera extends Object3D {
  coordinateSystem: number | null;
  renderTarget: RenderTarget;
  activeMipmapLevel: number;
  update(renderer: WebGLRenderer, scene: Scene): void;
  updateCoordinateSystem(): void;
}

export const Camera = views.Camera as { new (): Camera };
export const PerspectiveCamera = views.PerspectiveCamera as {
  new (fov?: number, aspect?: number, near?: number, far?: number): PerspectiveCamera;
};
export const OrthographicCamera = views.OrthographicCamera as {
  new (
    left?: number,
    right?: number,
    top?: number,
    bottom?: number,
    near?: number,
    far?: number
  ): OrthographicCamera;
};
export const StereoCamera = views.StereoCamera as { new (): StereoCamera };
export const ArrayCamera = views.ArrayCamera as {
  new (cameras?: PerspectiveCamera[]): ArrayCamera;
};
export const CubeCamera = views.CubeCamera as {
  new (near: number, far: number, renderTarget: RenderTarget): CubeCamera;
};

export interface Controls extends EventDispatcher {
  disconnect(): void;
  dispose(): void;
  update(delta?: number): void;
  keys: Record<string, string>;
  mouseButtons: { LEFT: number | null; MIDDLE: number | null; RIGHT: number | null };
  touches: { ONE: number | null; TWO: number | null };
  object: Object3D;
  enabled: boolean;
  domElement: any;
  state: number;
  connect(element: any): void;
}

export const Controls = views.Controls as {
  new (object: Object3D, element?: any): Controls;
};

export interface WebXRController {
  update(input: any, frame: any, referenceSpace: any): WebXRController;
  getHandSpace(): Object3D;
  getGripSpace(): Object3D;
  getTargetRaySpace(): Object3D;
  connect(input: any): WebXRController;
  disconnect(input: any): WebXRController;
  dispatchEvent(event: any): WebXRController;
}

export const WebXRController = views.WebXRController as { new (): WebXRController };

export interface LOD extends Object3D {
  copy(source: LOD): this;
  raycast(raycaster: Raycaster, intersects: any[]): void;
  readonly isLOD: true;
  matrixWorld: Matrix4;
  updateMatrixWorld(force?: boolean): void;
  update(camera: ProjectionCamera): void;
  getCurrentLevel(): number;
  levels: { object: Object3D; distance: number; hysteresis: number }[];
  autoUpdate: boolean;
  addLevel(object: Object3D, distance?: number, hysteresis?: number): LOD;
  removeLevel(distance: number): boolean;
  getObjectForDistance(distance: number): Object3D | null;
}

export const LOD = views.LOD as { new (): LOD };

export interface RectAreaLight extends Light {
  readonly isRectAreaLight: true;
  power: number;
  width: number;
  height: number;
  clone(): RectAreaLight;
}

export const RectAreaLight = views.RectAreaLight as {
  new (
    color?: string,
    intensity?: number,
    width?: number,
    height?: number
  ): RectAreaLight;
};

export interface LightProbe extends Light {
  readonly isLightProbe: true;
  sh: SphericalHarmonics3;
  fromJSON(json: { intensity: number; sh: number[] }): LightProbe;
}

export const LightProbe = views.LightProbe as {
  new (sh?: SphericalHarmonics3, intensity?: number): LightProbe;
};

import { three_motion } from "./motion.c";

const motion: any = three_motion({
  float32: Float32Array,
  array: Array,
  isView: (input: any) => ArrayBuffer.isView(input)
});

export interface Interpolant {
  settings: Record<string, number> | null;
  DefaultSettings_: Record<string, number>;
  getSettings_(): Record<string, number>;
  copySampleValue_(index: number): any[];
  intervalChanged_(right: number, start: number, end: number): void;
  interpolate_(right: number, start: number, time: number, end: number): any[];
  parameterPositions: number[];
  sampleValues: any[];
  valueSize: number;
  resultBuffer: any[];
  evaluate(t: number): any[];
}

type Interpolator = {
  new (times: number[], values: any[], size: number, result?: any[]): Interpolant;
};
export const Interpolant = motion.Interpolant as Interpolator;
export const DiscreteInterpolant = motion.DiscreteInterpolant as Interpolator;
export const LinearInterpolant = motion.LinearInterpolant as Interpolator;
export const CubicInterpolant = motion.CubicInterpolant as Interpolator;
export const QuaternionLinearInterpolant =
  motion.QuaternionLinearInterpolant as Interpolator;

export interface KeyframeTrack {
  TimeBufferType: typeof Float32Array;
  ValueBufferType: typeof Float32Array | typeof Array;
  DefaultInterpolation: number;
  name: string;
  times: number[];
  values: any[];
  ValueTypeName: string;
  getValueSize(): number;
  getInterpolation(): number;
  setInterpolation(method: number): KeyframeTrack;
  InterpolantFactoryMethodDiscrete(result?: any[]): Interpolant;
  InterpolantFactoryMethodLinear?(result?: any[]): Interpolant;
  InterpolantFactoryMethodSmooth?(result?: any[]): Interpolant;
  createInterpolant(result?: any[]): Interpolant;
  shift(seconds: number): KeyframeTrack;
  scale(factor: number): KeyframeTrack;
  trim(start: number, end: number): KeyframeTrack;
  validate(): boolean;
  clone(): KeyframeTrack;
  optimize(): KeyframeTrack;
}

type TrackConstructor = {
  toJSON(track: KeyframeTrack): Record<string, any>;
  new (
    name: string,
    times: number[],
    values: any[],
    interpolation?: number
  ): KeyframeTrack;
};
export const KeyframeTrack = motion.KeyframeTrack as TrackConstructor;
export const NumberKeyframeTrack = motion.NumberKeyframeTrack as TrackConstructor;
export const VectorKeyframeTrack = motion.VectorKeyframeTrack as TrackConstructor;
export const ColorKeyframeTrack = motion.ColorKeyframeTrack as TrackConstructor;
export const QuaternionKeyframeTrack =
  motion.QuaternionKeyframeTrack as TrackConstructor;
export const BooleanKeyframeTrack = motion.BooleanKeyframeTrack as TrackConstructor;
export const StringKeyframeTrack = motion.StringKeyframeTrack as TrackConstructor;

export interface AnimationClip {
  userData: Record<string, any>;
  toJSON(): Record<string, any>;
  uuid: string;
  name: string;
  duration: number;
  tracks: KeyframeTrack[];
  blendMode: number;
  resetDuration(): AnimationClip;
  trim(): AnimationClip;
  validate(): boolean;
  optimize(): AnimationClip;
  clone(): AnimationClip;
}

export const AnimationClip = motion.AnimationClip as {
  CreateFromMorphTargetSequence(
    name: string,
    targets: { name: string }[],
    fps: number,
    noLoop?: boolean
  ): AnimationClip;
  CreateClipsFromMorphTargetSequences(
    targets: { name: string }[],
    fps: number,
    noLoop?: boolean
  ): AnimationClip[];
  parseAnimation(data: any, bones: { name: string }[]): AnimationClip | null;
  parse(json: Record<string, any>): AnimationClip;
  toJSON(clip: AnimationClip): Record<string, any>;
  findByName(
    source: AnimationClip[] | { animations: AnimationClip[] },
    name: string
  ): AnimationClip | null;
  new (
    name?: string,
    duration?: number,
    tracks?: KeyframeTrack[],
    blendMode?: number
  ): AnimationClip;
};
export const AnimationUtils = motion.AnimationUtils as {
  convertArray(input: any, type: any): any;
  isTypedArray(input: any): boolean;
  subclip(
    source: AnimationClip,
    name: string,
    startFrame: number,
    endFrame: number,
    fps?: number
  ): AnimationClip;
  makeClipAdditive(
    target: AnimationClip,
    referenceFrame?: number,
    referenceClip?: AnimationClip,
    fps?: number
  ): AnimationClip;
  flattenJSON(
    keys: Record<string, any>[],
    times: number[],
    values: any[],
    propertyName: string
  ): void;
  getKeyframeOrder(times: number[]): number[];
  sortedArray(values: any[], stride: number, order: number[]): any[];
};

export interface TrackPath {
  nodeName?: string;
  objectName?: string;
  objectIndex?: string;
  propertyName: string;
  propertyIndex?: string;
}

export interface PropertyBinding {
  BindingType: {
    Direct: number;
    EntireArray: number;
    ArrayElement: number;
    HasFromToArray: number;
  };
  Versioning: { None: number; NeedsUpdate: number; MatrixWorldNeedsUpdate: number };
  GetterByBindingType: ((buffer: any[], offset: number) => void)[];
  SetterByBindingTypeAndVersioning: ((buffer: any[], offset: number) => void)[][];
  node: Object3D | null;
  parsedPath: TrackPath;
  rootNode: Object3D;
  path: string;
  bind(): void;
  unbind(): void;
  getValue(buffer: any[], offset: number): void;
  setValue(buffer: any[], offset: number): void;
}

interface CompositeBinding {
  bind(): void;
  unbind(): void;
  getValue(buffer: any[], offset: number): void;
  setValue(buffer: any[], offset: number): void;
}

export const PropertyBinding = motion.PropertyBinding as {
  Composite: {
    new (
      group: AnimationObjectGroup,
      path: string,
      parsedPath?: TrackPath
    ): CompositeBinding;
  };
  create(
    root: Object3D | AnimationObjectGroup,
    path: string,
    parsedPath?: TrackPath
  ): PropertyBinding | CompositeBinding;
  new (root: Object3D, path: string, parsedPath?: TrackPath): PropertyBinding;
  parseTrackName(path: string): TrackPath;
  sanitizeNodeName(name: string): string;
  findNode(root: Object3D, nodeName: string | number): Object3D | null;
};

export interface PropertyMixer {
  binding: PropertyBinding;
  buffer: any[];
  valueSize: number;
  cumulativeWeight: number;
  cumulativeWeightAdditive: number;
  referenceCount: number;
  useCount: number;
  accumulateAdditive(weight: number): void;
  saveOriginalState(): void;
  restoreOriginalState(): void;
  accumulate(index: number, weight: number): void;
  apply(index: number): void;
}

export const PropertyMixer = motion.PropertyMixer as {
  new (binding: PropertyBinding, type: string, size: number): PropertyMixer;
};

export interface AnimationObjectGroup {
  readonly isAnimationObjectGroup: boolean;
  readonly uuid: string;
  readonly nCachedObjects_: number;
  stats: { objects: { total: number; inUse: number }; bindingsPerObject: number };
  subscribe_(path: string, parsed?: TrackPath): PropertyBinding[];
  unsubscribe_(path: string): void;
  add(...objects: Object3D[]): void;
  remove(...objects: Object3D[]): void;
  uncache(...objects: Object3D[]): void;
}

export const AnimationObjectGroup = motion.AnimationObjectGroup as {
  new (...objects: Object3D[]): AnimationObjectGroup;
};

export interface AnimationMixer extends EventDispatcher {
  time: number;
  timeScale: number;
  getRoot(): Object3D;
  clipAction(clip: AnimationClip, root?: Object3D, blendMode?: number): AnimationAction;
  uncacheAction(clip: AnimationClip, root?: Object3D): void;
  uncacheClip(clip: AnimationClip): void;
  uncacheRoot(root: Object3D): void;
  existingAction(clip: AnimationClip, root?: Object3D): AnimationAction | null;
  stopAllAction(): AnimationMixer;
  update(delta: number): AnimationMixer;
  setTime(time: number): AnimationMixer;
}

export interface AnimationAction {
  blendMode: number;
  zeroSlopeAtStart: boolean;
  zeroSlopeAtEnd: boolean;
  startAt(time: number): AnimationAction;
  syncWith(action: AnimationAction): AnimationAction;
  fadeIn(duration: number): AnimationAction;
  fadeOut(duration: number): AnimationAction;
  stopFading(): AnimationAction;
  crossFadeFrom(
    other: AnimationAction,
    duration: number,
    warp?: boolean
  ): AnimationAction;
  crossFadeTo(
    other: AnimationAction,
    duration: number,
    warp?: boolean
  ): AnimationAction;
  warp(startTimeScale: number, endTimeScale: number, duration: number): AnimationAction;
  halt(duration: number): AnimationAction;
  stopWarping(): AnimationAction;
  time: number;
  timeScale: number;
  weight: number;
  enabled: boolean;
  paused: boolean;
  loop: number;
  repetitions: number;
  clampWhenFinished: boolean;
  play(): AnimationAction;
  stop(): AnimationAction;
  reset(): AnimationAction;
  isRunning(): boolean;
  isScheduled(): boolean;
  setLoop(loop: number, repetitions: number): AnimationAction;
  setDuration(duration: number): AnimationAction;
  setEffectiveWeight(weight: number): AnimationAction;
  getEffectiveWeight(): number;
  setEffectiveTimeScale(scale: number): AnimationAction;
  getEffectiveTimeScale(): number;
  getClip(): AnimationClip;
  getRoot(): Object3D;
  getMixer(): AnimationMixer;
}

export const AnimationMixer = motion.AnimationMixer as {
  new (root: Object3D): AnimationMixer;
};
export const AnimationAction = motion.AnimationAction as {
  new (
    mixer: AnimationMixer,
    clip: AnimationClip,
    root?: Object3D,
    blendMode?: number
  ): AnimationAction;
};

import { three_loaders } from "./loaders.c";

const loaders: any = three_loaders({
  Shape,
  createSkeleton: () => new Skeleton(),
  motion,
  materials,
  textures,
  attributes: attributeTypes,
  BufferGeometry,
  InstancedBufferGeometry,
  contours: contourTypes,
  nodes: { Scene, Group, Object3D, Bone, Mesh }
});
export const Cache = loaders.Cache as {
  enabled: boolean;
  files: Record<string, any>;
  add(key: string, data: any): void;
  get(key: string): any;
  remove(key: string): void;
  clear(): void;
};
export const LoaderUtils = loaders.LoaderUtils as {
  extractUrlBase(url: string): string;
  resolveURL(url: string, path: string): string;
};

interface LoaderAbortController {
  signal: {
    aborted: boolean;
    reason?: any;
    addEventListener(name: string, fn: (event: any) => void): void;
    removeEventListener(name: string, fn: (event: any) => void): void;
  };
  abort(reason?: any): void;
}

export interface LoadingManager {
  abortController: LoaderAbortController;
  abort(): this;
  addHandler(regex: RegExp, loader: Loader): LoadingManager;
  removeHandler(regex: RegExp): LoadingManager;
  getHandler(file: string): Loader | null;
  onStart?: (url: string, loaded: number, total: number) => void;
  onLoad?: () => void;
  onProgress?: (url: string, loaded: number, total: number) => void;
  onError?: (url: string) => void;
  itemStart(url: string): void;
  itemEnd(url: string): void;
  itemError(url: string): void;
  resolveURL(url: string): string;
  setURLModifier(fn?: (url: string) => string): LoadingManager;
}

export const LoadingManager = loaders.LoadingManager as {
  new (
    onLoad?: () => void,
    onProgress?: (url: string, loaded: number, total: number) => void,
    onError?: (url: string) => void
  ): LoadingManager;
};
export const DefaultLoadingManager = loaders.DefaultLoadingManager as LoadingManager;

export interface Loader {
  loadAsync(url: string, onProgress?: any): Promise<any>;
  abort(): this;
  load(
    url: string,
    onLoad?: (asset: any) => void,
    onProgress?: any,
    onError?: (url: any) => void
  ): any;
  parse(data: any): any;
  manager: LoadingManager;
  path: string;
  resourcePath: string;
  crossOrigin: string;
  withCredentials: boolean;
  requestHeader: Record<string, string>;
  setPath(path: string): Loader;
  setResourcePath(path: string): Loader;
  setCrossOrigin(value: string): Loader;
  setWithCredentials(value: boolean): Loader;
  setRequestHeader(headers: Record<string, string>): Loader;
}

export interface AssetLoader extends Loader {
  load(
    url: string | string[],
    onLoad?: (asset: any) => void,
    onProgress?: any,
    onError?: (url: any) => void
  ): any;
}

export interface FileLoader extends AssetLoader {
  setMimeType(value: string): FileLoader;
  setResponseType(value: string): FileLoader;
  mimeType: string;
  responseType: string;
}

export interface ImageBitmapLoader extends AssetLoader {
  readonly isImageBitmapLoader: true;
  setOptions(options: Record<string, any>): ImageBitmapLoader;
  options: Record<string, any>;
}

export interface AnimationLoader extends AssetLoader {
  parse(data: any[]): AnimationClip[];
}

export interface BufferGeometryLoader extends AssetLoader {
  parse(data: any): BufferGeometry;
}

export interface MaterialLoader extends AssetLoader {
  textures: Record<string, Texture>;
  setTextures(textures: Record<string, Texture>): MaterialLoader;
  createMaterialFromType(type: string): Material;
  parse(data: any): any;
}

export interface ObjectLoader extends AssetLoader {
  parseImagesAsync(data: any[]): Promise<Record<string, Source>>;
  parseAsync(data: any): Promise<Object3D>;
  parseGeometries(
    data: any[],
    shapes: Record<string, Shape>
  ): Record<string, BufferGeometry | ContourGeometry>;
  parseImages(data: any[], onLoad?: () => void): Record<string, Source>;
  parseTextures(data: any[], images: Record<string, Source>): Record<string, Texture>;
  parseShapes(data: any[]): Record<string, Shape>;
  parseSkeletons(data: any[], root: Object3D): Record<string, Skeleton>;
  bindSkeletons(root: Object3D, skeletons: Record<string, Skeleton>): void;
  bindLightTargets(root: Object3D): void;
  parseAnimations(json?: any[]): Record<string, AnimationClip>;
  parseMaterials(
    json: any[],
    textures: Record<string, Texture>
  ): Record<string, Material>;
  parseObject(
    data: any,
    geometries: any,
    materials: any,
    textures: any,
    animations: Record<string, AnimationClip>
  ): Object3D;
  parse(data: any, onLoad?: (object: Object3D) => void): Object3D;
}

export interface TextureDataLoader extends AssetLoader {
  parse: (input: any) => any;
}

export const Loader = loaders.Loader as {
  new (manager?: LoadingManager): Loader;
  DEFAULT_MATERIAL_NAME: string;
};
export const FileLoader = loaders.FileLoader as {
  new (manager?: LoadingManager): FileLoader;
};
export const ImageBitmapLoader = loaders.ImageBitmapLoader as {
  new (manager?: LoadingManager): ImageBitmapLoader;
};
export const ImageLoader = loaders.ImageLoader as {
  new (manager?: LoadingManager): AssetLoader;
};
export const TextureLoader = loaders.TextureLoader as {
  new (manager?: LoadingManager): AssetLoader;
};
export const CubeTextureLoader = loaders.CubeTextureLoader as {
  new (manager?: LoadingManager): AssetLoader;
};
export const AudioLoader = loaders.AudioLoader as {
  new (manager?: LoadingManager): AssetLoader;
};
export const DataTextureLoader = loaders.DataTextureLoader as {
  new (manager?: LoadingManager): TextureDataLoader;
};
export const CompressedTextureLoader = loaders.CompressedTextureLoader as {
  new (manager?: LoadingManager): TextureDataLoader;
};
export const AnimationLoader = loaders.AnimationLoader as {
  new (manager?: LoadingManager): AnimationLoader;
};
export const BufferGeometryLoader = loaders.BufferGeometryLoader as {
  new (manager?: LoadingManager): BufferGeometryLoader;
};
export const MaterialLoader = loaders.MaterialLoader as {
  createMaterialFromType(type: string): Material;
  new (manager?: LoadingManager): MaterialLoader;
};
export const ObjectLoader = loaders.ObjectLoader as {
  new (manager?: LoadingManager): ObjectLoader;
};
import { three_solids } from "./buffers.c";

const solids: any = three_solids();
loaders.solids = solids;
solids.curves = curves;
solids.attachGeometry = spatial.attachGeometry;

export interface SolidGeometry extends BufferGeometry {
  clone(): SolidGeometry;
  parameters: Record<string, any>;
  copy(source: SolidGeometry): SolidGeometry;
}

export interface PrimitiveGeometry extends SolidGeometry, Element {
  clone(): PrimitiveGeometry;
  copy(source: SolidGeometry): PrimitiveGeometry;
}

export const PlaneGeometry = solids.PlaneGeometry as {
  fromJSON(data: Record<string, any>): PrimitiveGeometry;
  new (
    width?: number,
    height?: number,
    widthSegments?: number,
    heightSegments?: number
  ): PrimitiveGeometry;
};
export const BoxGeometry = solids.BoxGeometry as {
  fromJSON(data: Record<string, any>): PrimitiveGeometry;
  new (
    width?: number,
    height?: number,
    depth?: number,
    widthSegments?: number,
    heightSegments?: number,
    depthSegments?: number
  ): PrimitiveGeometry;
};
export const SphereGeometry = solids.SphereGeometry as {
  fromJSON(data: Record<string, any>): PrimitiveGeometry;
  new (
    radius?: number,
    widthSegments?: number,
    heightSegments?: number,
    phiStart?: number,
    phiLength?: number,
    thetaStart?: number,
    thetaLength?: number
  ): PrimitiveGeometry;
};
export const CircleGeometry = solids.CircleGeometry as {
  fromJSON(data: Record<string, any>): PrimitiveGeometry;
  new (
    radius?: number,
    segments?: number,
    thetaStart?: number,
    thetaLength?: number
  ): PrimitiveGeometry;
};

export interface TubeGeometry extends SolidGeometry {
  clone(): TubeGeometry;
  tangents: Vector3[];
  binormals: Vector3[];
  normals: Vector3[];
  toJSON(): Record<string, any>;
}

export const PolyhedronGeometry = solids.PolyhedronGeometry as {
  fromJSON(data: Record<string, any>): SolidGeometry;
  new (
    vertices?: number[],
    indices?: number[],
    radius?: number,
    detail?: number
  ): SolidGeometry;
};
type RegularPolyhedron = {
  fromJSON(data: Record<string, any>): SolidGeometry;
  new (radius?: number, detail?: number): SolidGeometry;
};
export const TetrahedronGeometry = solids.TetrahedronGeometry as RegularPolyhedron;
export const OctahedronGeometry = solids.OctahedronGeometry as RegularPolyhedron;
export const IcosahedronGeometry = solids.IcosahedronGeometry as RegularPolyhedron;
export const DodecahedronGeometry = solids.DodecahedronGeometry as RegularPolyhedron;
export const LatheGeometry = solids.LatheGeometry as {
  fromJSON(data: Record<string, any>): SolidGeometry;
  new (
    points?: Vector2[],
    segments?: number,
    start?: number,
    length?: number
  ): SolidGeometry;
};
export const CapsuleGeometry = solids.CapsuleGeometry as {
  fromJSON(data: Record<string, any>): SolidGeometry;
  new (
    radius?: number,
    height?: number,
    capSegments?: number,
    radialSegments?: number,
    heightSegments?: number
  ): SolidGeometry;
};
export const TorusGeometry = solids.TorusGeometry as {
  fromJSON(data: Record<string, any>): SolidGeometry;
  new (
    radius?: number,
    tube?: number,
    radialSegments?: number,
    tubularSegments?: number,
    arc?: number
  ): SolidGeometry;
};
export const TorusKnotGeometry = solids.TorusKnotGeometry as {
  fromJSON(data: Record<string, any>): SolidGeometry;
  new (
    radius?: number,
    tube?: number,
    tubularSegments?: number,
    radialSegments?: number,
    p?: number,
    q?: number
  ): SolidGeometry;
};
export const TubeGeometry = solids.TubeGeometry as {
  fromJSON(data: Record<string, any>): TubeGeometry;
  new (
    path?: Curve3,
    tubularSegments?: number,
    radius?: number,
    radialSegments?: number,
    closed?: boolean
  ): TubeGeometry;
};
export const EdgesGeometry = solids.EdgesGeometry as {
  new (geometry?: BufferGeometry, thresholdAngle?: number): SolidGeometry;
};
export const WireframeGeometry = solids.WireframeGeometry as {
  new (geometry?: BufferGeometry): SolidGeometry;
};
import { three_nodes } from "./objects.c";

const nodes: any = three_nodes({
  Frustum,
  FrustumArray,
  OctahedronGeometry,
  PlaneGeometry,
  InterleavedBuffer,
  InterleavedBufferAttribute,
  InstancedBufferAttribute,
  RedFormat,
  MeshBasicMaterial,
  Box3,
  Sphere,
  DataTexture,
  RGBAFormat,
  FloatType,
  BufferGeometry,
  Float32BufferAttribute,
  Color,
  LineBasicMaterial,
  PointsMaterial,
  SpriteMaterial
});

export interface Line extends Object3D, MorphTargets {
  raycast(caster: Raycaster, hits: any[]): void;
  readonly isLine: true;
  copy(source: Line, recursive?: boolean): Line;
  geometry: BufferGeometry;
  material: LineBasicMaterial | LineDashedMaterial;
  computeLineDistances(): Line;
  clone(): Line;
}

type LineConstructor = {
  new (
    geometry?: BufferGeometry,
    material?: LineBasicMaterial | LineDashedMaterial
  ): Line;
};
export const Line = nodes.Line as LineConstructor;
export const LineLoop = nodes.LineLoop as {
  new (
    geometry?: BufferGeometry,
    material?: LineBasicMaterial | LineDashedMaterial
  ): Line & { readonly isLineLoop: true };
};
export const LineSegments = nodes.LineSegments as {
  new (
    geometry?: BufferGeometry,
    material?: LineBasicMaterial | LineDashedMaterial
  ): Line & { readonly isLineSegments: true };
};

export interface Points extends Object3D, MorphTargets {
  raycast(caster: Raycaster, hits: any[]): void;
  readonly isPoints: true;
  copy(source: Points, recursive?: boolean): Points;
  geometry: BufferGeometry;
  material: PointsMaterial;
  clone(): Points;
}

export const Points = nodes.Points as {
  new (geometry?: BufferGeometry, material?: PointsMaterial): Points;
};

export interface Sprite extends Object3D {
  raycast(caster: Raycaster, hits: any[]): void;
  readonly isSprite: true;
  count: number;
  geometry: BufferGeometry;
  copy(source: Sprite, recursive?: boolean): Sprite;
  material: SpriteMaterial;
  center: Vector2;
  clone(): Sprite;
}

export const Sprite = nodes.Sprite as { new (material?: SpriteMaterial): Sprite };

interface InstanceBounds {
  boundingBox: Box3 | null;
  boundingSphere: Sphere | null;
  computeBoundingBox(): void;
  computeBoundingSphere(): void;
}

export interface InstancedMesh extends Object3D, InstanceBounds {
  updateMorphTargets(): void;
  raycast(caster: Raycaster, hits: any[]): void;
  copy(source: InstancedMesh, recursive?: boolean): this;
  clone(recursive?: boolean): this;
  readonly isInstancedMesh: boolean;
  instanceMatrix: InstancedBufferAttribute;
  instanceColor: InstancedBufferAttribute | null;
  morphTexture: Texture | null;
  setMorphAt(i: number, mesh: { morphTargetInfluences: number[] }): void;
  getMorphAt(i: number, mesh: { morphTargetInfluences: number[] }): void;
  dispose(): void;
  count: number;
  geometry: BufferGeometry;
  setMatrixAt(i: number, matrix: Matrix4): void;
  getMatrixAt(i: number, matrix: Matrix4): void;
  setColorAt(i: number, color: Color): void;
  getColorAt(i: number, color: Color): void;
}

export const InstancedMesh = nodes.InstancedMesh as {
  new (
    geometry: Element | BufferGeometry | RadialGeometry,
    material: any,
    count: number
  ): InstancedMesh;
};

export interface BatchedMeshGeometryRange {
  vertexStart: number;
  vertexCount: number;
  reservedVertexCount: number;
  indexStart: number;
  indexCount: number;
  reservedIndexCount: number;
  start: number;
  count: number;
}

export interface BatchedMesh extends Object3D, InstanceBounds {
  onBeforeRender(...args: any[]): void;
  onBeforeShadow(...args: any[]): void;
  raycast(caster: Raycaster, hits: any[]): void;
  copy(source: BatchedMesh): this;
  getBoundingBoxAt(geometryId: number, target: Box3): Box3 | null;
  getBoundingSphereAt(geometryId: number, target: Sphere): Sphere | null;
  readonly isBatchedMesh: boolean;
  sortObjects: boolean;
  perObjectFrustumCulled: boolean;
  geometry: BufferGeometry;
  dispose(): void;
  setInstanceCount(count: number): void;
  setGeometrySize(vertices: number, indices: number): void;
  deleteInstance(id: number): this;
  deleteGeometry(id: number): this;
  setGeometryAt(id: number, geometry: BufferGeometry): number;
  optimize(): this;
  customSort: ((items: any[], camera: Camera) => void) | null;
  setCustomSort(fn: ((items: any[], camera: Camera) => void) | null): this;
  setGeometryIdAt(i: number, geometryId: number): this;
  validateInstanceId(i: number): void;
  validateGeometryId(i: number): void;
  getGeometryRangeAt(
    geometryId: number,
    target?: Partial<BatchedMeshGeometryRange>
  ): BatchedMeshGeometryRange;
  instanceCount: number;
  maxInstanceCount: number;
  unusedVertexCount: number;
  unusedIndexCount: number;
  addGeometry(
    geometry: BufferGeometry,
    reservedVertexCount?: number,
    reservedIndexCount?: number
  ): number;
  addInstance(geometryId: number): number;
  setMatrixAt(i: number, m: Matrix4): BatchedMesh;
  getMatrixAt(i: number, m: Matrix4): Matrix4;
  setColorAt(i: number, c: Color): BatchedMesh;
  getColorAt(i: number, c: Color): Color;
  setVisibleAt(i: number, visible: boolean): BatchedMesh;
  getVisibleAt(i: number): boolean;
  getGeometryIdAt(i: number): number;
}

export const BatchedMesh = nodes.BatchedMesh as {
  new (
    maxInstances: number,
    maxVertices: number,
    maxIndices?: number,
    material?: any
  ): BatchedMesh;
};

export interface SkinnedMesh extends Object3D {
  raycast(caster: Raycaster, hits: any[]): void;
  copy(source: SkinnedMesh, recursive?: boolean): this;
  clone(recursive?: boolean): this;
  isSkinnedMesh: boolean;
  geometry: BufferGeometry;
  material: any;
  skeleton: Skeleton;
  bindMode: string;
  bindMatrix: Matrix4;
  bindMatrixInverse: Matrix4;
  matrixWorld: Matrix4;
  boundingBox: Box3 | null;
  boundingSphere: Sphere | null;
  updateMatrixWorld(force?: boolean): void;
  applyBoneTransform(index: number, target: Vector3): Vector3;
  getVertexPosition(index: number, target: Vector3): Vector3;
  computeBoundingBox(): void;
  computeBoundingSphere(): void;
  bind(skeleton: Skeleton, bindMatrix?: Matrix4): void;
  normalizeSkinWeights(): void;
  pose(): void;
}

export const SkinnedMesh = nodes.SkinnedMesh as {
  new (geometry?: BufferGeometry, material?: any): SkinnedMesh;
};

export interface Skeleton {
  fromJSON(data: any, bones: Record<string, Bone>): this;
  uuid: string;
  boneTexture: Texture | null;
  init(): void;
  computeBoneTexture(): Skeleton;
  pose(): void;
  dispose(): void;
  toJSON(): {
    metadata: { version: number; type: string; generator: string };
    bones: string[];
    boneInverses: number[][];
    uuid: string;
  };
  bones: Bone[];
  boneInverses: Matrix4[];
  boneMatrices: number[];
  getBoneByName(name: string): Bone | undefined;
  calculateInverses(): void;
  update(): void;
  clone(): Skeleton;
}

export const Skeleton = nodes.Skeleton as {
  new (bones?: Bone[], inverses?: Matrix4[]): Skeleton;
};

export interface GridHelper extends Object3D {
  dispose(): void;
  material: LineBasicMaterial;
  geometry: BufferGeometry;
}

export interface AxesHelper extends GridHelper {
  setColors(
    x: ColorRepresentation,
    y: ColorRepresentation,
    z: ColorRepresentation
  ): AxesHelper;
}

export const AxesHelper = nodes.AxesHelper as { new (size?: number): AxesHelper };
export const GridHelper = nodes.GridHelper as {
  new (
    size?: number,
    divisions?: number,
    centerColor?: ColorRepresentation,
    color?: ColorRepresentation
  ): GridHelper;
};
export const PolarGridHelper = nodes.PolarGridHelper as {
  new (
    radius?: number,
    sectors?: number,
    rings?: number,
    divisions?: number,
    color1?: ColorRepresentation,
    color2?: ColorRepresentation
  ): GridHelper;
};

export interface ArrowHelper extends Object3D {
  copy(source: ArrowHelper): this;
  line: Line;
  cone: Mesh;
  dispose(): void;
  setDirection(dir: Vector3): void;
  setLength(value: number, headLength?: number, headWidth?: number): void;
  setColor(color: ColorRepresentation): void;
}

export const ArrowHelper = nodes.ArrowHelper as {
  new (
    direction?: Vector3,
    origin?: Vector3,
    length?: number,
    color?: ColorRepresentation,
    headLength?: number,
    headWidth?: number
  ): ArrowHelper;
};

export interface SceneHelper extends GridHelper {
  updateMatrixWorld(force?: boolean): void;
  update(): void;
}

export interface PlaneHelper extends Object3D {
  dispose(): void;
  geometry: BufferGeometry;
  update(): void;
  plane: Plane;
  size: number;
}

export interface Box3Helper extends SceneHelper {
  box: Box3;
}

export interface SkeletonHelper extends SceneHelper {
  readonly isSkeletonHelper: boolean;
  setColors(start: Color, end: Color): this;
  bones: Bone[];
  root: Object3D;
}

export interface LightHelper extends SceneHelper {
  light: Object3D;
  color?: ColorRepresentation;
  material: LineBasicMaterial;
}

interface HelperLine extends Object3D {
  material: LineBasicMaterial;
  geometry: BufferGeometry;
}

export interface DirectionalLightHelper extends LightHelper {
  targetLine: HelperLine;
  lightPlane: HelperLine;
}

export interface SpotLightHelper extends LightHelper {
  cone: HelperLine;
}

export const Box3Helper = nodes.Box3Helper as {
  new (box: Box3, color?: ColorRepresentation): Box3Helper;
};

export interface BoxHelper extends SceneHelper {
  object: Object3D;
  setFromObject(object: Object3D): this;
  copy(source: BoxHelper, recursive?: boolean): this;
}

export const BoxHelper = nodes.BoxHelper as {
  new (object: Object3D, color?: ColorRepresentation): BoxHelper;
};
export const PlaneHelper = nodes.PlaneHelper as {
  new (plane: Plane, size?: number, color?: ColorRepresentation): PlaneHelper;
};

export interface CameraHelper extends SceneHelper {
  pointMap: Record<string, number[]>;
  setColors(frustum: Color, cone: Color, up: Color, target: Color, cross: Color): this;
  camera: ProjectionCamera;
}

export const CameraHelper = nodes.CameraHelper as {
  new (camera: ProjectionCamera): CameraHelper;
};
export const SkeletonHelper = nodes.SkeletonHelper as {
  new (root: Object3D): SkeletonHelper;
};
export const DirectionalLightHelper = nodes.DirectionalLightHelper as {
  new (
    light: Object3D,
    size?: number,
    color?: ColorRepresentation
  ): DirectionalLightHelper;
};
export const HemisphereLightHelper = nodes.HemisphereLightHelper as {
  new (light: Object3D, size: number, color?: ColorRepresentation): LightHelper;
};
export const PointLightHelper = nodes.PointLightHelper as {
  new (light: PointLight, size?: number, color?: ColorRepresentation): LightHelper;
};
export const SpotLightHelper = nodes.SpotLightHelper as {
  new (light: SpotLight, color?: ColorRepresentation): SpotLightHelper;
};

import { three_audio } from "./audio.c";

const audio: any = three_audio({ Object3D });
loaders.AudioContext = audio.AudioContext;

/** The host's audio graph. It has the Web Audio node interface. */
export interface AudioHost {
  currentTime: number;
  destination: unknown;
  listener: unknown;
}

export const AudioContext = audio.AudioContext as {
  getContext(): AudioHost;
  setContext(context: AudioHost): void;
};

export interface AudioListener extends Object3D {
  context: AudioHost;
  gain: any;
  filter: unknown;
  timeDelta: number;
  getInput(): unknown;
  getFilter(): unknown;
  setFilter(filter: unknown): AudioListener;
  removeFilter(): AudioListener;
  getMasterVolume(): number;
  setMasterVolume(volume: number): AudioListener;
  updateMatrixWorld(force?: boolean): void;
}

export const AudioListener = audio.AudioListener as { new (): AudioListener };

export interface Audio extends Object3D {
  copy(source: Audio, recursive?: boolean): this;
  clone(recursive?: boolean): Audio;
  listener: AudioListener;
  context: AudioHost;
  gain: any;
  autoplay: boolean;
  buffer: unknown;
  detune: number;
  loop: boolean;
  loopStart: number;
  loopEnd: number;
  offset: number;
  duration: number | undefined;
  playbackRate: number;
  isPlaying: boolean;
  hasPlaybackControl: boolean;
  source: any;
  sourceType: string;
  filters: unknown[];
  getOutput(): unknown;
  setNodeSource(node: unknown): Audio;
  setMediaElementSource(element: unknown): Audio;
  setMediaStreamSource(stream: unknown): Audio;
  setBuffer(buffer: unknown): Audio;
  play(delay?: number): Audio | undefined;
  pause(): Audio | undefined;
  stop(delay?: number): Audio | undefined;
  connect(): Audio;
  disconnect(): Audio | undefined;
  getFilters(): unknown[];
  setFilters(filters: unknown[]): Audio;
  getFilter(): unknown;
  setFilter(filter: unknown): Audio;
  getDetune(): number;
  setDetune(cents: number): Audio;
  getPlaybackRate(): number;
  setPlaybackRate(rate: number): Audio | undefined;
  onEnded(): void;
  getLoop(): boolean;
  setLoop(loop: boolean): Audio | undefined;
  setLoopStart(seconds: number): Audio;
  setLoopEnd(seconds: number): Audio;
  getVolume(): number;
  setVolume(volume: number): Audio;
  updateMatrixWorld(force?: boolean): void;
}

export const Audio = audio.Audio as { new (listener: AudioListener): Audio };

export interface PositionalAudio extends Audio {
  panner: any;
  getRefDistance(): number;
  setRefDistance(distance: number): PositionalAudio;
  getRolloffFactor(): number;
  setRolloffFactor(factor: number): PositionalAudio;
  getDistanceModel(): string;
  setDistanceModel(model: string): PositionalAudio;
  getMaxDistance(): number;
  setMaxDistance(distance: number): PositionalAudio;
  setDirectionalCone(
    innerAngle: number,
    outerAngle: number,
    outerGain: number
  ): PositionalAudio;
}

export const PositionalAudio = audio.PositionalAudio as {
  new (listener: AudioListener): PositionalAudio;
};

export interface AudioAnalyser {
  analyser: any;
  data: number[];
  getFrequencyData(): number[];
  getAverageFrequency(): number;
}

export const AudioAnalyser = audio.AudioAnalyser as {
  new (audio: Audio, fftSize?: number): AudioAnalyser;
};

import { zx_three_canvas } from "./canvas.c";
import { attachWebGL } from "./webgl.ts";
import { three_providers } from "./providers.c";

const providers: any = three_providers({
  Canvas: zx_three_canvas,
  attachWebGL,
  CubeCamera,
  WebGLCubeRenderTarget,
  WebXRController,
  Color,
  WebGLRenderTarget
});

export interface ThreeCanvas extends Element {
  width: number;
  height: number;
  style: { display: string; width?: string; height?: string };
}

export const createCanvasElement = providers.createCanvasElement as () => ThreeCanvas;

export interface WebGLRenderer {
  readonly isWebGLRenderer: true;
  forceContextLoss(): void;
  forceContextRestore(): void;
  renderBufferDirect(
    camera: Camera,
    scene: Scene,
    geometry: BufferGeometry,
    material: Material,
    object: Object3D,
    group: { start: number; count: number } | null
  ): void;
  setAnimationLoop(callback: ((time: number, frame?: unknown) => void) | null): void;
  setOpaqueSort(compare: ((a: any, b: any) => number) | null): void;
  setTransparentSort(compare: ((a: any, b: any) => number) | null): void;
  xr: {
    enabled: boolean;
    isPresenting: boolean;
    cameraAutoUpdate: boolean;
    getController(index: number): Group;
    getControllerGrip(index: number): Group;
    getHand(index: number): Group;
  };
  initRenderTarget(target: RenderTarget): void;
  initTexture(texture: Texture): void;
  copyTextureToTexture(
    src: Texture,
    dst: Texture,
    region?: Box2 | null,
    position?: Vector2 | null,
    srcLevel?: number,
    dstLevel?: number
  ): void;
  copyFramebufferToTexture(
    texture: Texture,
    position?: Vector2 | null,
    level?: number
  ): void;
  readRenderTargetPixelsAsync<
    T extends number[] | Uint8Array | Uint16Array | Float32Array
  >(
    target: RenderTarget,
    x: number,
    y: number,
    width: number,
    height: number,
    buffer: T,
    face?: number
  ): Promise<T>;
  autoClear: boolean;
  autoClearColor: boolean;
  autoClearDepth: boolean;
  autoClearStencil: boolean;
  sortObjects: boolean;
  debug: { checkShaderErrors: boolean; onShaderError: Function | null };
  clippingPlanes: Plane[];
  localClippingEnabled: boolean;
  outputColorSpace: string;
  toneMapping: number;
  toneMappingExposure: number;
  transmissionResolutionScale: number;
  setViewport(x: number | Vector4, y?: number, width?: number, height?: number): void;
  getViewport(target: Vector4): Vector4;
  getCurrentViewport(target: Vector4): Vector4;
  setScissor(x: number | Vector4, y?: number, width?: number, height?: number): void;
  getScissor(target: Vector4): Vector4;
  setScissorTest(enabled: boolean): void;
  getScissorTest(): boolean;
  setRenderTarget(target: RenderTarget | null, face?: number, level?: number): void;
  getRenderTarget(): RenderTarget | null;
  getActiveCubeFace(): number;
  getActiveMipmapLevel(): number;
  resetState(): void;
  setClearColor(value: ColorRepresentation, alpha?: number): void;
  getClearColor(target: Color): Color;
  setClearAlpha(value: number): void;
  getClearAlpha(): number;
  clear(color?: boolean, depth?: boolean, stencil?: boolean): void;
  clearColor(): void;
  clearDepth(): void;
  clearStencil(): void;
  getContextAttributes(): Record<string, boolean>;
  readonly coordinateSystem: number;
  domElement: ThreeCanvas;
  extensions: Record<string, unknown>;
  info: { render: { frame: number; calls: number; triangles: number } };
  setSize(width: number, height: number, updateStyle?: boolean): void;
  getSize(target: Vector2): Vector2;
  setPixelRatio(ratio: number): void;
  getPixelRatio(): number;
  setDrawingBufferSize(width: number, height: number, pixelRatio: number): void;
  getDrawingBufferSize(target: Vector2): Vector2;
  getContext(): Record<string, number>;
  render(scene: Object3D, camera: Camera): void;
  readRenderTargetPixels(
    target: RenderTarget,
    x: number,
    y: number,
    width: number,
    height: number,
    buffer: number[] | Uint8Array | Uint16Array | Float32Array,
    activeCubeFaceIndex?: number
  ): void;
  dispose(): void;
}

export const WebGLRenderer = providers.WebGLRenderer as {
  new (options?: {
    context?: any;
    canvas?: ThreeCanvas | HTMLCanvasElement;
    alpha?: boolean;
    depth?: boolean;
    stencil?: boolean;
    antialias?: boolean;
    premultipliedAlpha?: boolean;
    preserveDrawingBuffer?: boolean;
    failIfMajorPerformanceCaveat?: boolean;
  }): WebGLRenderer;
};
export const WebGLUtils = providers.WebGLUtils as {
  new (
    context: Record<string, number>,
    extensions?: Record<string, unknown>
  ): { convert(type: number): number | null };
};

export interface PMREMGenerator {
  fromScene(
    scene: Scene,
    sigma?: number,
    near?: number,
    far?: number,
    options?: { size?: number; position?: Vector3 }
  ): RenderTarget;
  fromCubemap(texture: Texture): RenderTarget;
  fromEquirectangular(texture: Texture): RenderTarget;
  dispose(): void;
}

export const PMREMGenerator = providers.PMREMGenerator as {
  new (renderer: WebGLRenderer): PMREMGenerator;
};
export const ShaderChunk = materials.ShaderChunk as Record<string, string>;

export interface ShaderProgram {
  vertexShader: string;
  fragmentShader: string;
  uniforms: Record<string, ShaderUniform>;
}

export const ShaderLib = materials.ShaderLib as {
  basic: ShaderProgram;
  lambert: ShaderProgram;
  phong: ShaderProgram;
  standard: ShaderProgram;
  toon: ShaderProgram;
  matcap: ShaderProgram;
  points: ShaderProgram;
  dashed: ShaderProgram;
  depth: ShaderProgram;
  normal: ShaderProgram;
  sprite: ShaderProgram;
  background: ShaderProgram;
  backgroundCube: ShaderProgram;
  cube: ShaderProgram;
  equirect: ShaderProgram;
  distanceRGBA: ShaderProgram;
  shadow: ShaderProgram;
  physical: ShaderProgram;
};
