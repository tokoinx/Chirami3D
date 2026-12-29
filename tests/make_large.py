#!/usr/bin/env python3
"""Writes COUNT models like those from AI 3D generators: about 30,000 triangles and one 8192x8192 JPEG each.
usage: make_large.py FOLDER COUNT    needs macOS, or Pillow elsewhere"""
import array, json, math, os, random, struct, subprocess, sys, tempfile

folder, count = sys.argv[1], int(sys.argv[2])
os.makedirs(folder, exist_ok=True)
with tempfile.TemporaryDirectory() as work:
    side, noise = 8192, random.Random(1)
    rows = [bytes(v for x in range(side // 8) for c in range(3) for v in [noise.randrange(60, 230)]) for _ in range(side // 8)]
    with open(f'{work}/a.ppm', 'wb') as f: # small picture, enlarged below
        f.write(b'P6 %d %d 255\n' % (side // 8, side // 8) + b''.join(rows))
    if sys.platform == 'darwin':
        subprocess.run(['sips', '-s', 'format', 'jpeg', '-s', 'formatOptions', '80', '-z', str(side), str(side),
                        f'{work}/a.ppm', '--out', f'{work}/a.jpg'], check=True, stdout=subprocess.DEVNULL)
    else:
        from PIL import Image
        Image.open(f'{work}/a.ppm').resize((side, side), Image.BICUBIC).save(f'{work}/a.jpg', quality=80)
    picture = open(f'{work}/a.jpg', 'rb').read()

N = 122
for number in range(count):
    p, n, t, i = array.array('f'), array.array('f'), array.array('f'), array.array('I')
    for a in range(N + 1):
        for b in range(N + 1):
            u, v = b / N * 2 * math.pi, a / N * math.pi
            d = (math.sin(v) * math.cos(u), math.cos(v), math.sin(v) * math.sin(u))
            r = 1 + 0.15 * math.sin((3 + number % 5) * u) * math.sin(4 * v)
            p.extend(x * r for x in d); n.extend(d); t.extend((b / N, a / N))
            if a < N and b < N:
                k = a * (N + 1) + b
                i.extend((k, k + 1, k + N + 1, k + 1, k + N + 2, k + N + 1))
    parts = [p.tobytes(), n.tobytes(), t.tobytes(), i.tobytes(), picture + b'\0' * (-len(picture) % 4)]
    views, at = [], 0
    for part in parts:
        views.append({'buffer': 0, 'byteOffset': at, 'byteLength': len(part)}); at += len(part)
    vertices = (N + 1) ** 2
    text = json.dumps({
        'asset': {'version': '2.0'}, 'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3, 'material': 0}]}],
        'materials': [{'pbrMetallicRoughness': {'baseColorTexture': {'index': 0}, 'metallicFactor': 0}}],
        'textures': [{'source': 0}], 'images': [{'bufferView': 4, 'mimeType': 'image/jpeg'}],
        'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': vertices, 'type': 'VEC3', 'min': [-2] * 3, 'max': [2] * 3},
                      {'bufferView': 1, 'componentType': 5126, 'count': vertices, 'type': 'VEC3'},
                      {'bufferView': 2, 'componentType': 5126, 'count': vertices, 'type': 'VEC2'},
                      {'bufferView': 3, 'componentType': 5125, 'count': len(i), 'type': 'SCALAR'}],
        'bufferViews': views, 'buffers': [{'byteLength': at}]}).encode()
    text += b' ' * (-len(text) % 4)
    with open(f'{folder}/model{number:03}.glb', 'wb') as f:
        f.write(struct.pack('<4sIIII', b'glTF', 2, 28 + len(text) + at, len(text), 0x4E4F534A) + text + struct.pack('<II', at, 0x004E4942))
        for part in parts: f.write(part)
print(f'{count} files, {os.path.getsize(folder + "/model000.glb") / 1e6:.1f} MB each')
