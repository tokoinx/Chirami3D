<img src="docs/icon.png" width="96" alt="">

# Chirami3D

[![build](https://github.com/tokoinx/Chirami3D/actions/workflows/build.yml/badge.svg)](https://github.com/tokoinx/Chirami3D/actions/workflows/build.yml)

**Preview 3D models in Finder with the Space bar.** Select a `.glb`, `.gltf` or `.fbx` file, press Space, and look around the model without opening an app.

[日本語の README](README.ja.md)

![Chirami3D preview showing a small character peeking out of a box, with model details and controls](docs/preview-en.png)

*Chirami* (チラ見) is Japanese for a quick peek.

## Features

- Drag to rotate, scroll or pinch to zoom, right-drag to pan
- Plays animations, with a menu when the file has more than one
- Shows triangle count, largest mesh, vertices, materials, texture size and dimensions, which is handy before importing into a game engine
- Wireframe, floor grid and automatic rotation
- Opens Draco, Meshopt and KTX2 compressed `.glb` files
- Follows light and dark mode
- 14 languages: English, 日本語, 简体中文, 繁體中文, 한국어, Español, Français, Deutsch, Italiano, Português (Brasil), Русский, Tiếng Việt, ไทย, Bahasa Indonesia
- Works offline. The viewer page is blocked from contacting the internet

## Requirements

- macOS 13 or later (automatically tested on macOS 15 and 26)
- Apple's command line tools (`xcode-select --install`). Xcode itself is not needed

## Install

```bash
git clone https://github.com/tokoinx/Chirami3D.git
cd Chirami3D
bash install.sh
```

This builds the app on your Mac and puts it in `~/Applications`. Try it on `samples/chirami.glb`.

To update, run `git pull` and then `bash install.sh` again. To remove it, run `bash install.sh uninstall`.

## Limitations

- A `.gltf` file works only if its data is embedded. Quick Look can read only the selected file, so separate `.bin` files and images are out of reach. Export as `.glb` instead.
- For the same reason, an `.fbx` file with external textures appears without them.
- Finder icons do not change.

## Troubleshooting

If no preview appears:

- Open System Settings, search for "Extensions", and check that Chirami3D is on under Quick Look.
- Run `bash install.sh` again after installing another 3D app. Such apps can change how macOS identifies `.glb` files, and the installer checks for this.
- Open the file directly with `qlmanage -p file.glb`.
- Check the registration with `pluginkit -m -v -i com.tokoinx.chirami3d.preview`.

When reporting a problem, please include your macOS version and the output of `mdls -name kMDItemContentType file.glb`.

## Privacy

The extension runs in Apple's sandbox and can read only the file you preview. It has the `com.apple.security.network.client` permission because macOS's web view does not start without it. The page's Content Security Policy blocks connections to any outside server.

## Development

| Path | Contents |
| --- | --- |
| `Sources/PreviewViewController.swift` | The Quick Look extension |
| `Sources/ModelView.swift` | The model view, shared by the extension and the app |
| `Sources/Strings.swift` | Language selection |
| `Sources/main.swift` | The app, which is also a simple viewer |
| `web/viewer.js` | Source of the 3D viewer |
| `Resources/viewer` | The built viewer and its translations |

After changing `web/viewer.js`, rebuild it:

```bash
cd web
npm ci
npm run build
```

### Translations

Each language is one file in `Resources/viewer/locales`. To add one, copy `en.json`, translate it, and add its code to `CFBundleLocalizations` in both `Info.plist` files. Except for Japanese and English, the translations were made by AI and have not been checked by native speakers. Corrections are welcome.

## Original version

The original Japanese-only version, then called Peek3D, is kept on the [`original-ja`](https://github.com/tokoinx/Chirami3D/tree/original-ja) branch.

## License

[MIT](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the software it includes.
