// Generates samples/chirami.glb, a small animated model for trying out the preview.
import * as THREE from 'three';
import { GLTFExporter } from 'three/addons/exporters/GLTFExporter.js';
import { RoundedBoxGeometry } from 'three/addons/geometries/RoundedBoxGeometry.js';
import { writeFileSync } from 'node:fs';

globalThis.FileReader = class {
  readAsArrayBuffer(blob) { blob.arrayBuffer().then((b) => { this.result = b; this.onloadend(); }); }
};

const paint = (color, roughness = 0.6) => new THREE.MeshStandardMaterial({ color, roughness });
const mesh = (name, geometry, material, [x, y, z], [sx, sy, sz] = [1, 1, 1]) => {
  const m = new THREE.Mesh(geometry, material);
  m.name = name; m.position.set(x, y, z); m.scale.set(sx, sy, sz);
  return m;
};
const ball = new THREE.SphereGeometry(1, 40, 28);
const skin = paint(0xffb03b), dark = paint(0x2a2230, 0.25), white = paint(0xffffff, 0.3), blush = paint(0xff7f6b), leaf = paint(0x3fa66b);

const scene = new THREE.Scene();
scene.name = 'Chirami';
const wood = paint(0x2f7fb8, 0.75), rim = paint(0x9fd3ee, 0.7);
const wall = (n, x, z, w, d) => scene.add(mesh(n, new RoundedBoxGeometry(w, 1.3, d, 4, 0.06), wood, [x, 0.65, z]));
wall('Front', 0, 0.94, 2.2, 0.16); wall('Back', 0, -0.94, 2.2, 0.16); wall('Left', -1.02, 0, 0.16, 1.9); wall('Right', 1.02, 0, 0.16, 1.9);
scene.add(mesh('Band', new RoundedBoxGeometry(2.24, 0.22, 0.05, 4, 0.02), rim, [0, 0.45, 1.03]));

const head = new THREE.Group();
head.name = 'Head';
head.add(mesh('Body', ball, skin, [0, 0, 0], [0.82, 0.86, 0.78]));
for (const s of [-1, 1]) {
  head.add(mesh('Eye', ball, dark, [s * 0.29, 0.2, 0.69], [0.105, 0.145, 0.07]));
  head.add(mesh('Glint', ball, white, [s * 0.29 + 0.035, 0.26, 0.755], [0.034, 0.04, 0.018]));
  head.add(mesh('Cheek', ball, blush, [s * 0.5, 0.05, 0.605], [0.1, 0.055, 0.03]));
  const l = mesh('Leaf', ball, leaf, [s * 0.17, 0.98, 0], [0.2, 0.06, 0.1]);
  l.rotation.z = s * 0.5;
  head.add(l);
}
head.position.set(0, 1.62, 0.02);
scene.add(head);
for (const s of [-1, 1]) scene.add(mesh('Hand', ball, skin, [s * 0.62, 1.31, 0.95], [0.17, 0.12, 0.15]));

const times = [0, 2.0, 2.3, 2.9, 3.2, 3.6], y = [1.62, 1.62, 0.8, 0.8, 1.7, 1.62];
const q = (a) => new THREE.Quaternion().setFromEuler(new THREE.Euler(0, a, 0)).toArray();
const clip = new THREE.AnimationClip('Peek', -1, [
  new THREE.VectorKeyframeTrack('Head.position', times, y.flatMap((v) => [0, v, 0.02])),
  new THREE.QuaternionKeyframeTrack('Head.quaternion', [0, 0.4, 0.9, 1.5, 1.9, 3.6], [0.25, 0.25, -0.3, 0.45, 0.25, 0.25].flatMap(q)),
]);
const glb = await new GLTFExporter().parseAsync(scene, { binary: true, animations: [clip] });
writeFileSync(new URL('../samples/chirami.glb', import.meta.url), Buffer.from(glb));
