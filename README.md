<img src="docs/icon.png" width="96" alt="">

# Chirami3D

[![build](https://github.com/tokoinx/Chirami3D/actions/workflows/build.yml/badge.svg)](https://github.com/tokoinx/Chirami3D/actions/workflows/build.yml)

**See 3D models in Finder and Windows Explorer, without opening an app.** Look around a `.glb`, `.gltf` or `.fbx` model with the Space bar on a Mac or in the preview pane on Windows. The files also show the model itself as their icon.

[日本語の README](README.ja.md)

![Chirami3D preview showing a small character peeking out of a box, with model details and controls](docs/preview-en.png)

*Chirami* (チラ見) is Japanese for a quick peek.

## Features

- 3D pictures as file icons
- Drag to rotate, scroll or pinch to zoom, right-drag to pan
- Plays animations, with a menu when the file has more than one
- Shows triangle count, largest mesh, vertices, materials, texture size and dimensions, which is handy before importing into a game engine
- Wireframe, floor grid and automatic rotation
- Opens `.glb` files compressed with Draco, Meshopt or KTX2
- Follows light and dark mode
- 14 languages: English, 日本語, 简体中文, 繁體中文, 한국어, Español, Français, Deutsch, Italiano, Português (Brasil), Русский, Tiếng Việt, ไทย, Bahasa Indonesia
- Works on macOS and Windows, and offline. The viewer page is blocked from contacting the internet

## Requirements

**macOS**

- macOS 11 or later, on Apple silicon or Intel. The automatic tests run on macOS 15 and 26; on Intel, the test machine has no graphics card, so only the still picture described below is covered
- macOS 11 and 12 have not been tried on a real Mac. The code is checked with the compilers and the Safari engine of that time. On macOS 11 the Space bar preview is expected to show a still picture, because WebGL 2 is not available to apps there
- Apple's command line tools, which are free. The installer offers to add them. Xcode itself is not needed

**Windows**

- Windows 10 (version 1809) or later, 64-bit, on Intel, AMD or ARM processors. The automatic tests run on Windows Server 2025 and Windows 11 on ARM
- Microsoft Edge WebView2 Runtime for the preview pane. Windows 11 already has it

**Do you have a Windows PC, or a Mac with macOS 11 or 12?** Please [tell us how it works](https://github.com/tokoinx/Chirami3D/issues/new?template=report.yml). It takes about a minute, and "it works" helps too.

## Install

### macOS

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

### Windows

Paste this line into PowerShell and choose from the menu. Administrator rights are not needed.

```powershell
irm https://raw.githubusercontent.com/tokoinx/Chirami3D/main/windows/install.ps1 | iex
```

```
  [1] Install everything (recommended)
  [2] Preview pane only
  [3] 3D icons in Explorer only
  [4] Uninstall
  [5] Quit
```

Then select a `.glb` file in Explorer and press **Alt + P** to open the preview pane. Run the same line again to update, change or uninstall.

![Windows Explorer with 3D models as icons and a small character in the preview pane](docs/explorer.png)

The files come from the [latest release](https://github.com/tokoinx/Chirami3D/releases/latest) and go to `%LOCALAPPDATA%\Programs\Chirami3D`. They are not digitally signed.

## Limitations

- On Windows, the Space bar does nothing. Use the preview pane.
- A `.gltf` file works only if its data is embedded. The preview can read only the selected file, so separate `.bin` files and images are out of reach. Export as `.glb` instead.
- For the same reason, an `.fbx` file with external textures appears without them.
- Icons are still pictures. Files over 300 MB keep their normal icon, and KTX2 textures appear as plain color in icons.

## Troubleshooting

### macOS

If no preview or 3D icon appears:

- Open System Settings, search for "Extensions", and check that Chirami3D is on under Quick Look.
- In a folder with many large files, icons appear one after another the first time. macOS then remembers them.
- If old icons remain, reopen the folder or restart Finder.
- Run the installer again after installing another 3D app. Such apps can change how macOS identifies `.glb` files, and the installer checks for this.
- Open the file directly with `qlmanage -p file.glb`.
- Check the registration with `pluginkit -m -v -i com.tokoinx.chirami3d.preview`, or `com.tokoinx.chirami3d.thumbnail` for icons.

When reporting a problem, please include your macOS version and the output of `mdls -name kMDItemContentType file.glb`.

### Windows

- If icons do not appear, open Folder Options, View, and turn off "Always show icons, never thumbnails". Then reopen the folder.
- If the preview pane says that WebView2 is needed, install the free [WebView2 Runtime](https://developer.microsoft.com/microsoft-edge/webview2/).
- Explorer running as administrator does not show the icons, because Windows ignores apps installed for one user there.

When reporting a problem, please include your Windows version and any code shown in the preview pane.

## Privacy

On macOS, the extensions run in Apple's sandbox and can read only the file being shown. They have the `com.apple.security.network.client` permission because macOS's web view does not start without it. On Windows, the preview runs in Windows' own preview host with its lowest level of rights. On both systems, the preview page's Content Security Policy blocks connections to any outside server.

## Development

| Path | Contents |
| --- | --- |
| `Sources/PreviewViewController.swift` | The Space bar preview extension |
| `Sources/ThumbnailProvider.swift` | The Finder icon extension |
| `Sources/SmallJPEG.swift` | Fast reading of large textures for icons |
| `Sources/ModelView.swift` | The model view, shared by the preview extension and the app |
| `Sources/Strings.swift` | Language selection |
| `Sources/main.swift` | The app, which is also a simple viewer |
| `web/viewer.js` | Source of the 3D viewer |
| `Resources/viewer` | The built viewer and its translations, shared by both systems |
| `windows/src/preview.cpp`, `windows/src/thumbnail.cpp` | The Windows preview pane and icons |
| `core/` | Reading a model and drawing its icon, in C++, shared by both systems |
| `windows/install.ps1` | The Windows installer |

After changing `web/viewer.js`, rebuild it:

```bash
cd web
npm ci
npm run build
```

To build the Windows version, use Visual Studio 2022 with C++ and CMake:

```powershell
cmake -S windows -B build -A x64
cmake --build build --config Release
```

A new version number in `windows/CMakeLists.txt` publishes a release once the Windows tests pass on `main`.

### Translations

Each language is one file in `Resources/viewer/locales`. To add one, copy `en.json`, translate it, and add its code to `CFBundleLocalizations` in the three `Info.plist` files in `Resources`. Except for Japanese and English, the translations were made by AI and have not been checked by native speakers. Corrections are welcome.

## Original version

The original Japanese-only version, then called Peek3D, is kept on the [`original-ja`](https://github.com/tokoinx/Chirami3D/tree/original-ja) branch.

## License

[MIT](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the software it includes.
