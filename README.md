<img src="docs/icon.png" width="96" alt="">

# Chirami3D

[![build](https://github.com/tokoinx/Chirami3D/actions/workflows/build.yml/badge.svg)](https://github.com/tokoinx/Chirami3D/actions/workflows/build.yml)

**See 3D models in Finder, without opening an app.** Press the Space bar on a `.glb`, `.gltf` or `.fbx` file to look around the model. Files in `.glb` and `.gltf` format also show the model itself as their icon.

[日本語の README](README.ja.md)

![Chirami3D preview showing a small character peeking out of a box, with model details and controls](docs/preview-en.png)

*Chirami* (チラ見) is Japanese for a quick peek.

## Features

- 3D pictures as Finder icons for `.glb` and `.gltf` files
- Drag to rotate, scroll or pinch to zoom, right-drag to pan
- Plays animations, with a menu when the file has more than one
- Shows triangle count, largest mesh, vertices, materials, texture size and dimensions, which is handy before importing into a game engine
- Wireframe, floor grid and automatic rotation
- The preview opens Draco, Meshopt and KTX2 compressed `.glb` files
- Follows light and dark mode
- 14 languages: English, 日本語, 简体中文, 繁體中文, 한국어, Español, Français, Deutsch, Italiano, Português (Brasil), Русский, Tiếng Việt, ไทย, Bahasa Indonesia
- Works offline. The viewer page is blocked from contacting the internet

## Requirements

- macOS 13 or later, on Apple silicon or Intel (automatically tested on macOS 15 and 26; on Intel, the drawing of the Space bar preview is not covered by the tests)
- Apple's command line tools, which are free. The installer offers to add them. Xcode itself is not needed

## Install

Paste this line into Terminal and choose from the menu:

```bash
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/tokoinx/Chirami3D/main/get.sh)"
```

```
  [1] Install everything (recommended)
  [2] Space bar preview only
  [3] 3D icons in Finder only
  [4] Uninstall
  [5] Quit
```

The app is built on your Mac and placed in `~/Applications`. Run the same line again to update, change what is installed, or uninstall.

If you prefer to read the code first:

```bash
git clone https://github.com/tokoinx/Chirami3D.git
cd Chirami3D
bash install.sh
```

To skip the menu, add `all`, `preview`, `icons` or `uninstall` after `install.sh`. You can try the result on `samples/chirami.glb`.

## Limitations

- A `.gltf` file works only if its data is embedded. Quick Look can read only the selected file, so separate `.bin` files and images are out of reach. Export as `.glb` instead.
- For the same reason, an `.fbx` file with external textures appears without them.
- Icons are still pictures. `.fbx` files, files compressed with Draco or Meshopt, and files over 300 MB keep their normal icon. KTX2 textures appear as plain color.

## Troubleshooting

If no preview or 3D icon appears:

- Open System Settings, search for "Extensions", and check that Chirami3D is on under Quick Look.
- In a folder with many large files, icons appear one after another the first time. macOS then remembers them.
- If old icons remain, reopen the folder or restart Finder.
- Run the installer again after installing another 3D app. Such apps can change how macOS identifies `.glb` files, and the installer checks for this.
- Open the file directly with `qlmanage -p file.glb`.
- Check the registration with `pluginkit -m -v -i com.tokoinx.chirami3d.preview`, or `com.tokoinx.chirami3d.thumbnail` for icons.

When reporting a problem, please include your macOS version and the output of `mdls -name kMDItemContentType file.glb`.

## Privacy

The extensions run in Apple's sandbox and can read only the file being shown. They have the `com.apple.security.network.client` permission because macOS's web view does not start without it. The preview page's Content Security Policy blocks connections to any outside server.

## Development

| Path | Contents |
| --- | --- |
| `Sources/PreviewViewController.swift` | The Space bar preview extension |
| `Sources/ThumbnailProvider.swift` | The Finder icon extension |
| `Sources/ModelFile.swift`, `Sources/ModelPicture.swift` | Reading a model and drawing its icon |
| `Sources/SmallJPEG.swift` | Fast reading of large textures for icons |
| `Sources/ModelView.swift` | The model view, shared by the preview extension and the app |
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

Each language is one file in `Resources/viewer/locales`. To add one, copy `en.json`, translate it, and add its code to `CFBundleLocalizations` in the three `Info.plist` files in `Resources`. Except for Japanese and English, the translations were made by AI and have not been checked by native speakers. Corrections are welcome.

## Original version

The original Japanese-only version, then called Peek3D, is kept on the [`original-ja`](https://github.com/tokoinx/Chirami3D/tree/original-ja) branch.

## License

[MIT](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the software it includes.
