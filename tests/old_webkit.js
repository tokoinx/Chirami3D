// Opens the viewer in the WebKit of an older Safari: node old_webkit.js <repository folder>
// Those test builds have no WebGL 2, so the first round expects the still picture. The second round replaces
// WebGL 2 with a stand-in that draws nothing, to check that every kind of file is still read correctly.
const http = require('http'), fs = require('fs'), path = require('path');
const root = path.resolve(process.argv[2] || '.'), engine = require('playwright')[process.env.ENGINE || 'webkit'];
const files = ['samples/chirami.glb', 'tests/models/draco.glb', 'tests/models/meshopt.glb', 'tests/models/textured.fbx'];
const types = { js: 'text/javascript', html: 'text/html', json: 'application/json', wasm: 'application/wasm' };
const dot = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M/wHwAEAQH/7yMK/gAAAABJRU5ErkJggg==', 'base64');
let model = '';

http.createServer((request, response) => {
  const name = request.url.split('?')[0];
  try {
    if (name === '/model/current') return response.end(fs.readFileSync(path.join(root, model)));
    if (name === '/model/picture') return response.setHeader('Content-Type', 'image/png').end(dot);
    const data = fs.readFileSync(path.join(root, 'Resources/viewer', name));
    response.setHeader('Content-Type', types[name.split('.').pop()] || 'text/plain');
    response.end(data);
  } catch { response.statusCode = 404; response.end(); }
}).listen(8123);

function standIn() {
  const original = HTMLCanvasElement.prototype.getContext;
  HTMLCanvasElement.prototype.getContext = function (kind, ...rest) {
    if (kind !== 'webgl2') return original.call(this, kind, ...rest);
    const numbers = {}, answers = {
      canvas: this, drawingBufferWidth: 300, drawingBufferHeight: 150,
      getContextAttributes: () => ({ alpha: true, antialias: true }),
      getSupportedExtensions: () => [], getExtension: () => null, isContextLost: () => false,
      getShaderPrecisionFormat: () => ({ precision: 23, rangeMin: 127, rangeMax: 127 }),
      getParameter: (n) => n === numbers.VERSION ? 'WebGL 2.0' : n === numbers.SCISSOR_BOX || n === numbers.VIEWPORT ? [0, 0, 300, 150] : 4096,
      getProgramParameter: (_, n) => n === numbers.ACTIVE_UNIFORMS || n === numbers.ACTIVE_ATTRIBUTES ? 0 : true,
      getShaderParameter: () => true, getProgramInfoLog: () => '', getShaderInfoLog: () => '', getShaderSource: () => '',
      getError: () => 0, checkFramebufferStatus: () => numbers.FRAMEBUFFER_COMPLETE, getUniformBlockIndex: () => 0, getAttribLocation: () => 0,
    };
    for (const key in WebGL2RenderingContextNumbers) numbers[key] = WebGL2RenderingContextNumbers[key];
    return new Proxy(answers, { get: (o, key) => key in o ? o[key] : key in numbers ? numbers[key] : /^[A-Z_0-9]+$/.test(String(key)) ? (numbers[key] = 50000 + Object.keys(numbers).length) : () => ({}) });
  };
  window.WebGL2RenderingContextNumbers = {};
}

(async () => {
  const browser = await engine.launch();
  console.log('WebKit of Safari', browser.version());
  let failed = false;
  for (const expected of ['picture', 'ready']) for (model of files) {
    const page = await browser.newPage();
    const log = [];
    page.on('console', (m) => log.push(m.text().slice(0, 200)));
    page.on('pageerror', (e) => log.push(String(e).slice(0, 200)));
    if (expected === 'ready') await page.addInitScript(standIn);
    await page.goto('http://localhost:8123/index.html?lang=en&file=' + path.basename(model));
    await page.waitForFunction(() => document.body.dataset.state, null, { timeout: 20000 }).catch(() => {});
    const [state, info] = await page.evaluate(() => [document.body.dataset.state, document.getElementById('info').textContent]);
    const good = state === expected && (expected === 'picture' || /Triangles[\d,]{3}/.test(info));
    console.log(good ? 'PASS' : 'FAIL', model, state, info);
    if (!good) { failed = true; console.log(log.join('\n')); }
    await page.close();
  }
  process.exit(failed ? 1 : 0);
})();
