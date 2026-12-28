#!/bin/bash
# Builds Chirami3D and installs it in ~/Applications.
#   bash install.sh             build and install (run again to update)
#   bash install.sh uninstall   remove
set -euo pipefail
cd "$(dirname "$0")"

# msg "English" "Japanese"
msg() { if [[ "${LC_ALL:-${LANG:-}}" == ja* ]]; then echo "$2"; else echo "$1"; fi; }

DEST="$HOME/Applications/Chirami3D.app"
EXT_ID="com.tokoinx.chirami3d.preview"
LSREG="/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"

if [[ "$(uname)" != "Darwin" ]]; then msg "Please run this on macOS." "macOS で実行してください。"; exit 1; fi

if [[ "${1:-}" == "uninstall" ]]; then
  pluginkit -r "$DEST/Contents/PlugIns/Chirami3DPreview.appex" 2>/dev/null || true
  "$LSREG" -u "$DEST" 2>/dev/null || true
  rm -rf "$DEST"
  qlmanage -r >/dev/null 2>&1 || true
  msg "Removed." "取り外しました。"
  exit 0
fi

if ! xcrun --sdk macosx --show-sdk-path >/dev/null 2>&1; then
  msg "Apple's command line tools are missing. Install them with the next command, then try again." \
    "Apple の開発ツールがありません。次を実行し、入れ終わってから、もう一度お試しください。"
  echo "  xcode-select --install"
  exit 1
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
APP="$WORK/Chirami3D.app"
EXT="$APP/Contents/PlugIns/Chirami3DPreview.appex"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$EXT/Contents/MacOS" "$EXT/Contents/Resources"
FLAGS=(-O -swift-version 5 -sdk "$(xcrun --sdk macosx --show-sdk-path)" -target "$(uname -m)-apple-macos13.0")

msg "1/4 Building…" "1/4 組み立てています…"
xcrun swiftc "${FLAGS[@]}" -module-name Chirami3D Sources/main.swift Sources/ModelView.swift Sources/Strings.swift -o "$APP/Contents/MacOS/Chirami3D"
# An extension has no main of its own; it starts at NSExtensionMain, provided by macOS
xcrun swiftc "${FLAGS[@]}" -module-name Chirami3DPreview -parse-as-library -application-extension \
  Sources/PreviewViewController.swift Sources/ModelView.swift Sources/Strings.swift \
  -Xlinker -e -Xlinker _NSExtensionMain -o "$EXT/Contents/MacOS/Chirami3DPreview"
cp Resources/App-Info.plist "$APP/Contents/Info.plist"
cp Resources/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
cp Resources/Extension-Info.plist "$EXT/Contents/Info.plist"
cp -R Resources/viewer "$EXT/Contents/Resources/viewer"

msg "2/4 Checking how this Mac identifies .glb files…" "2/4 この Mac での .glb の種類名を調べています…"
xcrun swiftc "${FLAGS[@]}" Sources/detect_types.swift -o "$WORK/detect_types"
KEY=":NSExtension:NSExtensionAttributes:QLSupportedContentTypes"
while IFS= read -r uti; do
  [[ -z "$uti" ]] && continue
  if ! /usr/libexec/PlistBuddy -c "Print $KEY" "$EXT/Contents/Info.plist" | grep -qxF "    $uti"; then
    /usr/libexec/PlistBuddy -c "Add $KEY: string $uti" "$EXT/Contents/Info.plist"
    echo "    + $uti"
  fi
done < <("$WORK/detect_types")

msg "3/4 Signing…" "3/4 署名しています…"
xattr -cr "$APP"
codesign --force --sign - --entitlements Resources/Chirami3D.entitlements "$EXT"
codesign --force --sign - --entitlements Resources/Chirami3D.entitlements "$APP"
codesign --verify --deep --strict "$APP"

msg "4/4 Registering with macOS…" "4/4 macOS に登録しています…"
mkdir -p "$HOME/Applications"
rm -rf "$DEST"
ditto "$APP" "$DEST"
"$LSREG" -f "$DEST"
pluginkit -a "$DEST/Contents/PlugIns/Chirami3DPreview.appex"
pluginkit -e use -i "$EXT_ID" || true
qlmanage -r >/dev/null 2>&1 || true
qlmanage -r cache >/dev/null 2>&1 || true
open "$DEST"
sleep 2

if pluginkit -m -i "$EXT_ID" | grep -q "$EXT_ID"; then
  msg "Done. Select a .glb file in Finder and press the Space bar." \
    "完了しました。Finder で .glb を選び、スペースキーを押してください。"
else
  msg "Installed, but the extension is not registered yet. In System Settings, search for \"Extensions\" and turn on Chirami3D under Quick Look." \
    "導入しましたが、拡張の登録を確認できませんでした。システム設定で「拡張機能」を検索し、クイックルックの Chirami3D をオンにしてください。"
fi
