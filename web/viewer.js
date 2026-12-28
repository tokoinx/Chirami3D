// Peek3D の表示部分。モデルは同じスキーム内の "model/current" から読む（外部通信なし）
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
const fileName = new URLSearchParams(location.search).get('file') || '';
const num = (n) => Math.round(n).toLocaleString('ja-JP');
let missing = 0; // 読めなかった外部ファイルの数

function fail(message) {
  $('status').className = 'error';
  $('status').textContent = message;
  $('status').hidden = false;
  document.body.dataset.state = 'error';
}

function explain(err) {
  const text = String(err?.message || err);
  if (/\.gltf$/i.test(fileName) && missing > 0) {
    return 'この .gltf は、別ファイル（.bin や画像）を参照しています。\nクイックルックは選んだファイルしか読めないため、表示できません。\n.glb で書き出すと表示できます。';
  }
  return '表示できませんでした。\n' + text.slice(0, 300);
}

function start() {
  const renderer = new THREE.WebGLRenderer({ antialias: true, alpha: true });
  renderer.setPixelRatio(Math.min(devicePixelRatio, 2));
  renderer.toneMapping = THREE.NeutralToneMapping; // 元の色を保ちやすい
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
  controls.autoRotateSpeed = 6; // 1周 = 60/6 = 10秒

  // 必要なときだけ描く（止まっている間は電力を使わない）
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
  manager.onLoad = invalidate; // 遅れて届いた画像を反映する
  const draco = new DRACOLoader(manager).setDecoderPath(base + 'libs/draco/');
  const ktx2 = new KTX2Loader(manager).setTranscoderPath(base + 'libs/basis/').detectSupport(renderer);

  async function load() {
    const url = base + 'model/current' // 名前は渡さず、選ばれた 1 つを固定名で読む;
    if (/\.fbx$/i.test(fileName)) {
      const root = await new FBXLoader(manager).loadAsync(url);
      return { root, clips: root.animations || [] };
    }
    const loader = new GLTFLoader(manager).setDRACOLoader(draco).setKTX2Loader(ktx2).setMeshoptDecoder(MeshoptDecoder);
    const gltf = await loader.loadAsync(url);
    const root = gltf.scene || gltf.scenes[0];
    if (!root) throw new Error('ファイルの中にシーンがありません。');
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
      clips.forEach((c, i) => select.add(new Option(c.name || `動き ${i + 1}`, i)));
      select.hidden = clips.length < 2;
      select.onchange = () => play(+select.value);
      $('play').hidden = false;
      $('play').onclick = () => setPlaying(!playing);
      const setPlaying = (v) => { playing = v; $('play').textContent = v ? '停止' : '再生'; $('play').setAttribute('aria-pressed', v); invalidate(); };
      setPlaying(true);
    }

    root.updateWorldMatrix(true, true);
    const box = new THREE.Box3().setFromObject(root, true);
    if (box.isEmpty()) throw new Error('表示できる形状がありません。');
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

    // 床の格子（1マスは 1・10・100… のうち大きさに合うもの）
    const cell = 10 ** Math.floor(Math.log10(radius));
    const div = Math.min(Math.ceil((radius * 4) / cell), 80);
    const grid = new THREE.GridHelper(div * cell, div, 0x888888, 0x888888);
    grid.material.transparent = true;
    grid.material.opacity = 0.28;
    grid.material.depthWrite = false;
    grid.position.set(center.x, box.min.y - radius * 0.001, center.z);
    scene.add(grid);

    // 数える
    let tris = 0, verts = 0, meshes = 0, biggest = 0;
    const mats = new Set(), texs = new Set();
    root.traverse((o) => {
      if (!o.isMesh || !o.geometry?.attributes.position) return;
      const g = o.geometry, copies = o.isInstancedMesh ? o.count : 1;
      const t = Math.floor((g.index ? g.index.count : g.attributes.position.count) / 3);
      meshes += copies; tris += t * copies; verts += g.attributes.position.count * copies;
      biggest = Math.max(biggest, t);
      for (const m of [o.material].flat()) if (m) mats.add(m);
    });
    let maxTex = 0;
    for (const m of mats) for (const v of Object.values(m)) if (v?.isTexture) {
      texs.add(v.source);
      maxTex = Math.max(maxTex, v.image?.width || 0, v.image?.height || 0);
    }
    const f = (n) => Number(n.toPrecision(3)).toLocaleString('ja-JP', { maximumFractionDigits: 4 });
    const rows = [
      ['三角形', num(tris)],
      ['最大のメッシュ', num(biggest) + ' 三角形'],
      ['頂点', num(verts)],
      ['メッシュ', num(meshes)],
      ['マテリアル', num(mats.size)],
      ['テクスチャ', texs.size ? `${num(texs.size)}（最大 ${maxTex}px）` : 'なし'],
      ['大きさ 幅×高×奥', `${f(size.x)} × ${f(size.y)} × ${f(size.z)}`],
    ];
    if (clips.length) rows.push(['アニメーション', num(clips.length)]);
    if (missing) rows.push(['読めない外部ファイル', num(missing)]);
    for (const [k, v] of rows) {
      const dt = document.createElement('dt'), dd = document.createElement('dd');
      dt.textContent = k; dd.textContent = v;
      $('info').append(dt, dd);
    }

    const toggle = (id, fn) => { $(id).onclick = () => { const v = $(id).getAttribute('aria-pressed') !== 'true'; $(id).setAttribute('aria-pressed', v); fn(v); invalidate(); }; };
    toggle('info-btn', (v) => { $('info').hidden = !v; });
    toggle('wire', (v) => { for (const m of mats) if ('wireframe' in m) m.wireframe = v; });
    toggle('grid', (v) => { grid.visible = v; });
    toggle('spin', (v) => { controls.autoRotate = v; });
    $('home').onclick = home;

    // 最初に一周だけ回って見せる。触れたら止まる。
    const stopSpin = () => { controls.autoRotate = false; $('spin').setAttribute('aria-pressed', false); };
    renderer.domElement.addEventListener('pointerdown', stopSpin);
    if (!clips.length && !matchMedia('(prefers-reduced-motion: reduce)').matches) {
      controls.autoRotate = true;
      $('spin').setAttribute('aria-pressed', true);
      const t = setTimeout(stopSpin, 10000);
      for (const [el, ev] of [[$('spin'), 'click'], [renderer.domElement, 'pointerdown']]) el.addEventListener(ev, () => clearTimeout(t), { once: true });
    }

    $('status').hidden = true;
    $('bar').hidden = false;
    invalidate();
    document.body.dataset.state = 'ready';
  }).catch((e) => { console.error(e); fail(explain(e)); });
}

try { start(); } catch (e) { console.error(e); fail(explain(e)); }
