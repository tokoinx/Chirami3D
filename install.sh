#!/bin/bash
# Peek3D を組み立てて ~/Applications に入れる。
#   bash install.sh             組み立てと導入（更新も同じ）
#   bash install.sh uninstall   取り外し
set -euo pipefail
cd "$(dirname "$0")"

DEST="$HOME/Applications/Peek3D.app"
EXT_ID="com.tokoinx.peek3d.preview"
LSREG="/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"

if [[ "$(uname)" != "Darwin" ]]; then echo "macOS で実行してください。"; exit 1; fi

if [[ "${1:-}" == "uninstall" ]]; then
  pluginkit -r "$DEST/Contents/PlugIns/Peek3DPreview.appex" 2>/dev/null || true
  "$LSREG" -u "$DEST" 2>/dev/null || true
  rm -rf "$DEST"
  qlmanage -r >/dev/null 2>&1 || true
  echo "取り外しました。"
  exit 0
fi

if ! xcrun --sdk macosx --show-sdk-path >/dev/null 2>&1; then
  echo "Apple の開発ツールがありません。次を実行し、入れ終わってから、もう一度お試しください。"
  echo "  xcode-select --install"
  exit 1
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
APP="$WORK/Peek3D.app"
EXT="$APP/Contents/PlugIns/Peek3DPreview.appex"
mkdir -p "$APP/Contents/MacOS" "$EXT/Contents/MacOS" "$EXT/Contents/Resources"
FLAGS=(-O -swift-version 5 -sdk "$(xcrun --sdk macosx --show-sdk-path)" -target "$(uname -m)-apple-macos13.0")

echo "1/4 組み立てています…"
xcrun swiftc "${FLAGS[@]}" -module-name Peek3D Sources/main.swift Sources/ModelView.swift -o "$APP/Contents/MacOS/Peek3D"
# 拡張は main を持たず、macOS 側の入口（NSExtensionMain）から始まる
xcrun swiftc "${FLAGS[@]}" -module-name Peek3DPreview -parse-as-library -application-extension \
  Sources/PreviewViewController.swift Sources/ModelView.swift \
  -Xlinker -e -Xlinker _NSExtensionMain -o "$EXT/Contents/MacOS/Peek3DPreview"
cp Resources/App-Info.plist "$APP/Contents/Info.plist"
cp Resources/Extension-Info.plist "$EXT/Contents/Info.plist"
cp -R Resources/viewer "$EXT/Contents/Resources/viewer"

echo "2/4 この Mac での .glb の種類名を調べています…"
xcrun swiftc "${FLAGS[@]}" Sources/detect_types.swift -o "$WORK/detect_types"
KEY=":NSExtension:NSExtensionAttributes:QLSupportedContentTypes"
while IFS= read -r uti; do
  [[ -z "$uti" ]] && continue
  if ! /usr/libexec/PlistBuddy -c "Print $KEY" "$EXT/Contents/Info.plist" | grep -qxF "    $uti"; then
    /usr/libexec/PlistBuddy -c "Add $KEY: string $uti" "$EXT/Contents/Info.plist"
    echo "    追加: $uti"
  fi
done < <("$WORK/detect_types")

echo "3/4 署名しています…"
xattr -cr "$APP"
codesign --force --sign - --entitlements Resources/Peek3D.entitlements "$EXT"
codesign --force --sign - --entitlements Resources/Peek3D.entitlements "$APP"
codesign --verify --deep --strict "$APP"

echo "4/4 macOS に登録しています…"
mkdir -p "$HOME/Applications"
rm -rf "$DEST"
ditto "$APP" "$DEST"
"$LSREG" -f "$DEST"
pluginkit -a "$DEST/Contents/PlugIns/Peek3DPreview.appex"
pluginkit -e use -i "$EXT_ID" || true
qlmanage -r >/dev/null 2>&1 || true
qlmanage -r cache >/dev/null 2>&1 || true
open "$DEST"
sleep 2

if pluginkit -m -i "$EXT_ID" | grep -q "$EXT_ID"; then
  echo "完了しました。Finder で .glb を選び、スペースキーを押してください。"
else
  echo "導入しましたが、拡張の登録を確認できませんでした。システム設定で「拡張機能」を検索し、クイックルックの Peek3D をオンにしてください。"
fi
