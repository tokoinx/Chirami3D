# Third-party notices

The viewer in `Resources/viewer` includes the following software. Version numbers of npm packages are in `web/package-lock.json`.

| Software | License | Used for |
| --- | --- | --- |
| [three.js](https://github.com/mrdoob/three.js) | MIT, © 2010-2026 three.js authors | 3D rendering and file loading |
| [fflate](https://github.com/101arrowz/fflate) (bundled with three.js) | MIT, © Arjun Barrett | Compressed FBX data |
| [meshoptimizer decoder](https://github.com/zeux/meshoptimizer) (bundled with three.js) | MIT, © Arseny Kapoulkine | Meshopt compression |
| [KTX-Parse](https://github.com/donmccurdy/KTX-Parse) (bundled with three.js) | MIT, © Don McCurdy | KTX2 textures |
| [zstddec](https://github.com/donmccurdy/zstddec) (bundled with three.js) | MIT, © Don McCurdy; includes Zstandard, BSD, © Meta Platforms | KTX2 textures |
| [Draco](https://github.com/google/draco) | Apache License 2.0, © Google | Draco compression |
| [Basis Universal](https://github.com/BinomialLLC/basis_universal) | Apache License 2.0, © Binomial LLC | KTX2 textures |

The code that draws icons, in `core/third_party`, includes:

| Software | License | Used for |
| --- | --- | --- |
| [cgltf](https://github.com/jkuhlmann/cgltf), with [jsmn](https://github.com/zserge/jsmn) | MIT, © Johannes Kuhlmann; MIT, © Serge A. Zaitsev | Reading glTF files |
| [ufbx](https://github.com/ufbx/ufbx) | MIT, © Samuli Raivio | Reading FBX files |
| [Draco](https://github.com/google/draco) decoder | Apache License 2.0, © Google | Draco compression |
| [meshoptimizer](https://github.com/zeux/meshoptimizer) decoder | MIT, © Arseny Kapoulkine | Meshopt compression |

The Windows version also includes:

| Software | License | Used for |
| --- | --- | --- |
| [WebView2 Loader](https://aka.ms/webview) | BSD-style, © Microsoft Corporation | Starting WebView2. The license text is in the Windows package |

License texts: [MIT (three.js)](licenses/three.txt), [Apache License 2.0](licenses/Apache-2.0.txt), [cgltf and jsmn](core/third_party/cgltf.h) (at the end of the file), [ufbx](licenses/ufbx.txt), [meshoptimizer](licenses/meshoptimizer.txt).
