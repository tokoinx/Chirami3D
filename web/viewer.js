// The viewer. The model is always read from "model/current"; nothing is loaded from the network.
import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';
import { GLTFLoader } from 'three/addons/loaders/GLTFLoader.js';
import { FBXLoader } from 'three/addons/loaders/FBXLoader.js';
import { DRACOLoader } from 'three/addons/loaders/DRACOLoader.js';
import { KTX2Loader } from 'three/addons/loaders/KTX2Loader.js';
import { MeshoptDecoder } from 'three/addons/libs/meshopt_decoder.module.js';
import { RoomEnvironment } from 'three/addons/environments/RoomEnvironment.js';

const $ = (id) => document.getElementById(id);
const base = new URL('.', location.href).href;
const query = new URLSearchParams(location.search);
const fileName = query.get('file') || '';
const lang = query.get('lang') || 'en';
const num = (n) => Math.round(n).toLocaleString(lang);
let missing = 0; // external files that could not be read
let strings = {};
const t = (key, values = {}) => (strings[key] ?? key).replace(/\{(\w+)\}/g, (_, name) => values[name] ?? '');

function fail(message) {
  $('status').className = 'error';
  $('status').textContent = message;
  $('status').hidden = false;
  document.body.dataset.state = 'error';
}

function explain(err) {
  const text = String(err?.message || err);
  if (/\.gltf$/i.test(fileName) && missing > 0) return t('externalGltf');
  return t('failed') + '\n' + text.slice(0, 300);
}

/// Without WebGL 2 (macOS 11, or a computer without a graphics card) the app draws a still picture instead.
async function showPicture(err) {
  const answer = await fetch(base + 'model/picture').catch(() => null);
  if (!answer?.ok) throw err;
  const image = new Image();
  image.src = URL.createObjectURL(await answer.blob());
  $('stage').appendChild(image);
  $('note').textContent = t('stillPicture');
  $('note').hidden = false;
  $('status').hidden = true;
  document.body.dataset.state = 'picture';
}

function start() {
  let renderer;
  try {
    renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
  } catch (err) {
    return showPicture(err);
  }
  renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
  renderer.toneMapping = THREE.NeutralToneMapping; // keeps colors close to the original
  $('stage').appendChild(renderer.domElement);

  const scene = new THREE.Scene();
  const pmrem = new THREE.PMREMGenerator(renderer);
  scene.environment = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
  const sun = new THREE.DirectionalLight(0xffffff, 1.2);
  sun.position.set(3, 5, 4);
  scene.add(sun);

  const camera = new THREE.PerspectiveCamera(40, 1, 0.01, 1000);
  const controls = new OrbitControls(camera, renderer.domElement);
  controls.enableDamping = true;
  controls.autoRotateSpeed = 6; // one turn takes 60 / 6 = 10 seconds

  // Draw only when something changes, so a still model uses no power
  const timer = new THREE.Timer();
  let queued = false, mixer = null, playing = false;
  const invalidate = () => { if (!queued) { queued = true; requestAnimationFrame(frame); } };
  function frame(now) {
    queued = false;
    timer.update(now);
    const dt = Math.min(timer.getDelta(), 0.1);
    if (mixer && playing) mixer.update(dt);
    const moving = controls.update(dt);
    renderer.render(scene, camera);
    if (moving || controls.autoRotate || (mixer && playing)) invalidate();
  }
  controls.addEventListener('change', invalidate);

  function resize() {
    const w = innerWidth || 1, h = innerHeight || 1;
    renderer.setSize(w, h);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    invalidate();
  }
  addEventListener('resize', resize);
  resize();

  const manager = new THREE.LoadingManager();
  manager.onError = () => { missing++; };
  manager.onLoad = invalidate; // show textures that arrive late
  const draco = new DRACOLoader(manager).setDecoderPath(base + 'libs/draco/');
  const ktx2 = new KTX2Loader(manager).setTranscoderPath(base + 'libs/basis/').detectSupport(renderer);

  async function load() {
    const url = base + 'model/current';
    if (/\.fbx$/i.test(fileName)) {
      const root = await new FBXLoader(manager).loadAsync(url);
      return { root, clips: root.animations || [] };
    }
    const loader = new GLTFLoader(manager).setDRACOLoader(draco).setKTX2Loader(ktx2).setMeshoptDecoder(MeshoptDecoder);
    const gltf = await loader.loadAsync(url);
    const root = gltf.scene || gltf.scenes[0];
    if (!root) throw new Error(t('noScene'));
    return { root, clips: gltf.animations || [] };
  }

  load().then(({ root, clips }) => {
    scene.add(root);
    if (clips.length) {
      mixer = new THREE.AnimationMixer(root);
      let action = null;
      const play = (i) => { action?.stop(); action = mixer.clipAction(clips[i]); action.play(); mixer.update(0); invalidate(); };
      play(0);
      const select = $('clips');
      clips.forEach((c, i) => select.add(new Option(c.name || t('clip', { n: i + 1 }), i)));
      select.hidden = clips.length < 2;
      select.onchange = () => play(+select.value);
      $('play').hidden = false;
      $('play').onclick = () => setPlaying(!playing);
      const setPlaying = (v) => { playing = v; $('play').textContent = t(v ? 'stop' : 'play'); $('play').setAttribute('aria-pressed', v); invalidate(); };
      setPlaying(true);
    }

    root.updateWorldMatrix(true, true);
    const box = new THREE.Box3().setFromObject(root, true);
    if (box.isEmpty()) throw new Error(t('noShape'));
    const size = box.getSize(new THREE.Vector3());
    const center = box.getCenter(new THREE.Vector3());
    const radius = Math.max(size.length() / 2, 1e-6);

    camera.near = radius / 200;
    camera.far = radius * 200;
    controls.minDistance = radius * 0.05;
    controls.maxDistance = radius * 40;
    function home() {
      const v = THREE.MathUtils.degToRad(camera.fov) / 2;
      const h = Math.atan(Math.tan(v) * camera.aspect);
      const d = (radius / Math.sin(Math.min(v, h))) * 1.02;
      controls.target.copy(center);
      camera.position.copy(center).add(new THREE.Vector3(0.55, 0.35, 1).normalize().multiplyScalar(d));
      camera.updateProjectionMatrix();
      controls.update();
      invalidate();
    }
    home();

    // Floor grid. One square is 1, 10, 100… units, whichever suits the model
    const cell = 10 ** Math.floor(Math.log10(radius));
    const div = Math.min(Math.ceil((radius * 4) / cell), 80);
    const grid = new THREE.GridHelper(div * cell, div, 0x888888, 0x888888);
    grid.material.transparent = true;
    grid.material.opacity = 0.28;
    grid.material.depthWrite = false;
    grid.position.set(center.x, box.min.y - radius * 0.001, center.z);
    scene.add(grid);

    // Count what is inside
    let tris = 0, verts = 0, meshes = 0, biggest = 0;
    const mats = new Set(), texs = new Set();
    root.traverse((o) => {
      if (!o.isMesh || !o.geometry?.attributes.position) return;
      const g = o.geometry, copies = o.isInstancedMesh ? o.count : 1;
      const count = Math.floor((g.index ? g.index.count : g.attributes.position.count) / 3);
      meshes += copies; tris += count * copies; verts += g.attributes.position.count * copies;
      biggest = Math.max(biggest, count);
      for (const m of [o.material].flat()) if (m) mats.add(m);
    });
    let maxTex = 0;
    for (const m of mats) for (const v of Object.values(m)) if (v?.isTexture) {
      texs.add(v.source);
      maxTex = Math.max(maxTex, v.image?.width || 0, v.image?.height || 0);
    }
    const f = (n) => Number(n.toPrecision(3)).toLocaleString(lang, { maximumFractionDigits: 4 });
    const rows = [
      [t('triangles'), num(tris)],
      [t('biggest'), t('biggestValue', { n: num(biggest) })],
      [t('vertices'), num(verts)],
      [t('meshes'), num(meshes)],
      [t('materials'), num(mats.size)],
      [t('textures'), texs.size ? t('textureValue', { n: num(texs.size), px: maxTex }) : t('none')],
      [t('size'), `${f(size.x)} × ${f(size.y)} × ${f(size.z)}`],
    ];
    if (clips.length) rows.push([t('animationCount'), num(clips.length)]);
    if (missing) rows.push([t('missing'), num(missing)]);
    for (const [k, v] of rows) {
      const dt = document.createElement('dt'), dd = document.createElement('dd');
      dt.textContent = k; dd.textContent = v;
      $('info').append(dt, dd);
    }

    const toggle = (id, fn) => { $(id).onclick = () => { const v = $(id).getAttribute('aria-pressed') !== 'true'; $(id).setAttribute('aria-pressed', v); fn(v); invalidate(); }; };
    toggle('info-btn', (v) => { $('info').hidden = !v; });
    if (innerWidth < 560) $('info-btn').click(); // in a narrow pane the details would cover the model
    toggle('wire', (v) => { for (const m of mats) if ('wireframe' in m) m.wireframe = v; });
    toggle('grid', (v) => { grid.visible = v; });
    toggle('spin', (v) => { controls.autoRotate = v; });
    $('home').onclick = home;

    // Turn once to show every side, and stop as soon as the model is touched
    const stopSpin = () => { controls.autoRotate = false; $('spin').setAttribute('aria-pressed', false); };
    renderer.domElement.addEventListener('pointerdown', stopSpin);
    if (!clips.length && !matchMedia('(prefers-reduced-motion: reduce)').matches) {
      controls.autoRotate = true;
      $('spin').setAttribute('aria-pressed', true);
      const spinTimer = setTimeout(stopSpin, 10000);
      for (const [el, ev] of [[$('spin'), 'click'], [renderer.domElement, 'pointerdown']]) el.addEventListener(ev, () => clearTimeout(spinTimer), { once: true });
    }

    $('status').hidden = true;
    $('bar').hidden = false;
    invalidate();
    document.body.dataset.state = 'ready';
  }).catch((e) => { console.error(e); fail(explain(e)); });
}

async function main() {
  strings = await (await fetch(base + 'locales/' + encodeURIComponent(lang) + '.json')).json();
  document.documentElement.lang = lang;
  for (const el of document.querySelectorAll('[data-i18n]')) el.textContent = t(el.dataset.i18n);
  $('clips').setAttribute('aria-label', t('animations'));
  await start();
}

main().catch((e) => { console.error(e); fail(explain(e)); });
