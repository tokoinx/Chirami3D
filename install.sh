#!/bin/bash
# Builds Chirami3D and installs it in ~/Applications.
#   bash install.sh             choose from a menu
#   bash install.sh all         Space bar preview and Finder icons
#   bash install.sh preview     Space bar preview only
#   bash install.sh icons       Finder icons only
#   bash install.sh uninstall   remove
set -euo pipefail
cd "$(dirname "$0")"

DEST="$HOME/Applications/Chirami3D.app"
OLD="$HOME/Applications/Peek3D.app" # the name before Chirami3D
ID="com.tokoinx.chirami3d"
LSREG="/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister"

JA=no
if [[ "$(defaults read -g AppleLanguages 2>/dev/null | sed -n 2p)" == *ja* ]]; then JA=yes; fi
msg() { if [[ $JA == yes ]]; then echo "$2"; else echo "$1"; fi; } # msg "English" "Japanese"

# ask "English" "Japanese": yes unless the answer starts with n
ask() {
  local answer
  read -r -p "$(msg "$1 [Y/n] " "$2 [Y/n] ")" answer || return 1
  [[ ! "$answer" =~ ^[Nn] ]]
}

remove_app() { # path
  local extension
  for extension in "$1"/Contents/PlugIns/*.appex; do
    [[ -d "$extension" ]] && pluginkit -r "$extension" 2>/dev/null || true
  done
  "$LSREG" -u "$1" 2>/dev/null || true
  rm -rf "$1"
}

refresh() {
  qlmanage -r >/dev/null 2>&1 || true
  qlmanage -r cache >/dev/null 2>&1 || true
}

choose() {
  local installed answer
  echo
  msg "Chirami3D: look inside 3D files in Finder" "Chirami3D：Finder で 3D ファイルの中身をチラ見"
  if [[ -d "$DEST" ]]; then
    installed="$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" "$DEST/Contents/Info.plist" 2>/dev/null || echo "?")"
    msg "Installed version: $installed" "導入済みの版：$installed"
  fi
  echo
  msg "  [1] Install everything (recommended)" "  [1] すべて入れる（おすすめ）"
  msg "  [2] Space bar preview only" "  [2] スペースキーのプレビューだけ"
  msg "  [3] 3D icons in Finder only" "  [3] Finder の 3D アイコンだけ"
  msg "  [4] Uninstall" "  [4] 取り外す"
  msg "  [5] Quit" "  [5] やめる"
  echo
  while true; do
    read -r -p "$(msg "Choose a number [1]: " "番号を選んでください [1]：")" answer || answer=5
    case "$answer" in
      ""|1) CHOICE=all; return ;;
      2) CHOICE=preview; return ;;
      3) CHOICE=icons; return ;;
      4) CHOICE=uninstall; return ;;
      5|q|Q) CHOICE=quit; return ;;
      *) msg "Please enter a number from 1 to 5." "1 から 5 の番号を入力してください。" ;;
    esac
  done
}

if [[ "$(uname)" != "Darwin" ]]; then msg "Please run this on macOS." "macOS で実行してください。"; exit 1; fi
if [[ "$(sw_vers -productVersion | cut -d. -f1)" -lt 11 ]]; then msg "macOS 11 or later is required." "macOS 11 以降が必要です。"; exit 1; fi

INTERACTIVE=no
CHOICE="${1:-}"
if [[ -z "$CHOICE" ]]; then
  if [[ -t 0 ]]; then INTERACTIVE=yes; choose; else CHOICE=all; fi
fi

case "$CHOICE" in
  all|preview|icons) ;;
  quit) exit 0 ;;
  uninstall)
    remove_app "$DEST"
    refresh
    msg "Removed." "取り外しました。"
    exit 0 ;;
  *) sed -n '3,7s/^# *//p' "$(basename "$0")"; exit 2 ;;
esac

if ! xcrun --sdk macosx --show-sdk-path >/dev/null 2>&1; then
  msg "Apple's command line tools are needed to build the app (free, no Xcode required)." \
    "組み立てに Apple のコマンドラインツールが必要です（無料、Xcode 本体は不要）。"
  if [[ $INTERACTIVE == yes ]] && ask "Install them now?" "今すぐ入れますか？"; then
    xcode-select --install || true
    msg "Follow the window that opened. When it finishes, run this again." "開いた画面に従って入れてください。終わったら、もう一度実行してください。"
  else
    echo "  xcode-select --install"
  fi
  exit 1
fi

if [[ -d "$OLD" && $INTERACTIVE == yes ]] &&
  ask "The old version, Peek3D, conflicts with Chirami3D. Remove it?" "以前の Peek3D が残っていて、Chirami3D と競合します。取り外しますか？"; then
  remove_app "$OLD"
fi

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
APP="$WORK/Chirami3D.app"
PLUGINS="$APP/Contents/PlugIns"
FLAGS=(-O -swift-version 5 -sdk "$(xcrun --sdk macosx --show-sdk-path)" -target "$(uname -m)-apple-macos11.0")
KEY=":NSExtension:NSExtensionAttributes:QLSupportedContentTypes"

# Lists the type names this Mac uses for the given file extensions in an Info.plist
add_types() { # plist, extensions...
  local plist="$1" uti
  shift
  while IFS= read -r uti; do
    [[ -z "$uti" ]] && continue
    if ! /usr/libexec/PlistBuddy -c "Print $KEY" "$plist" | grep -qxF "    $uti"; then
      /usr/libexec/PlistBuddy -c "Add $KEY: string $uti" "$plist"
      echo "    + $uti"
    fi
  done < <("$WORK/detect_types" "$@")
}

# The C++ part that reads and draws models, one file per processor core
build_core() {
  local file jobs=() options=(-O2 -w -fvisibility=hidden -Icore/third_party -isysroot "$(xcrun --sdk macosx --show-sdk-path)" -target "$(uname -m)-apple-macos11.0")
  mkdir "$WORK/core"
  for file in core/*.cpp core/third_party/*.cpp core/third_party/meshopt/*.cpp; do
    xcrun clang++ -std=c++20 "${options[@]}" -c "$file" -o "$WORK/core/$(basename "$file").o" &
    jobs+=($!)
  done
  xcrun clang "${options[@]}" -c core/third_party/ufbx.c -o "$WORK/core/ufbx.o" &
  jobs+=($!)
  for file in "${jobs[@]}"; do wait "$file"; done # stops here if one of them failed
}

# An extension has no main of its own; it starts at NSExtensionMain, provided by macOS
build_extension() { # name, plist, sources...
  local name="$1" plist="$2"
  shift 2
  mkdir -p "$PLUGINS/$name.appex/Contents/MacOS" "$PLUGINS/$name.appex/Contents/Resources"
  xcrun swiftc "${FLAGS[@]}" -module-name "$name" -parse-as-library -application-extension "$@" \
    -Xlinker -e -Xlinker _NSExtensionMain -o "$PLUGINS/$name.appex/Contents/MacOS/$name"
  cp "$plist" "$PLUGINS/$name.appex/Contents/Info.plist"
}

msg "1/3 Building (this can take a minute)…" "1/3 組み立てています（1 分ほどかかることがあります）…"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$PLUGINS"
build_core
DRAW=(Sources/ModelPicture.swift Sources/SmallJPEG.swift -import-objc-header core/chirami_core.h "$WORK"/core/*.o -lc++)
VIEWER=(Sources/ModelView.swift Sources/Strings.swift "${DRAW[@]}")
xcrun swiftc "${FLAGS[@]}" -module-name Chirami3D Sources/main.swift "${VIEWER[@]}" -o "$APP/Contents/MacOS/Chirami3D"
xcrun swiftc "${FLAGS[@]}" Sources/detect_types.swift -o "$WORK/detect_types"
cp Resources/App-Info.plist "$APP/Contents/Info.plist"
cp Resources/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
if [[ $CHOICE != icons ]]; then
  build_extension Chirami3DPreview Resources/Preview-Info.plist Sources/PreviewViewController.swift "${VIEWER[@]}"
  cp -R Resources/viewer "$PLUGINS/Chirami3DPreview.appex/Contents/Resources/viewer"
  add_types "$PLUGINS/Chirami3DPreview.appex/Contents/Info.plist" glb gltf fbx
else
  cp -R Resources/viewer "$APP/Contents/Resources/viewer" # the app's own viewer needs these
fi
if [[ $CHOICE != preview ]]; then
  build_extension Chirami3DThumbnail Resources/Thumbnail-Info.plist Sources/ThumbnailProvider.swift "${DRAW[@]}"
  add_types "$PLUGINS/Chirami3DThumbnail.appex/Contents/Info.plist" glb gltf fbx
fi

msg "2/3 Signing…" "2/3 署名しています…"
xattr -cr "$APP"
for bundle in "$PLUGINS"/*.appex "$APP"; do
  codesign --remove-signature "$bundle" 2>/dev/null || true
  codesign --force --sign - --entitlements Resources/Chirami3D.entitlements "$bundle"
done
codesign --verify --deep --strict "$APP"

msg "3/3 Registering with macOS…" "3/3 macOS に登録しています…"
mkdir -p "$HOME/Applications"
if [[ -d "$DEST" ]]; then remove_app "$DEST"; fi
ditto "$APP" "$DEST"
"$LSREG" -f "$DEST"
MISSING=no
for extension in "$DEST"/Contents/PlugIns/*.appex; do
  name="$ID.$(basename "$extension" .appex | sed 's/Chirami3D//' | tr '[:upper:]' '[:lower:]')"
  pluginkit -a "$extension"
  pluginkit -e use -i "$name" || true
  sleep 1
  pluginkit -m -i "$name" | grep "$name" >/dev/null || MISSING=yes
done
refresh

echo
if [[ $MISSING == yes ]]; then
  msg "Installed, but macOS has not turned it on yet. In System Settings (System Preferences on macOS 12 or earlier), search for \"Extensions\" and turn on Chirami3D under Quick Look." \
    "導入しましたが、まだ有効になっていません。システム設定（macOS 12 以前はシステム環境設定）で「拡張機能」を検索し、クイックルックの Chirami3D をオンにしてください。"
else
  msg "Done." "完了しました。"
fi
if [[ $CHOICE != icons ]]; then
  msg "- Select a .glb file in Finder and press the Space bar." "・Finder で .glb を選び、スペースキーを押してください。"
fi
if [[ $CHOICE != preview ]]; then
  msg "- 3D icons appear as Finder redraws each folder. If old icons remain, reopen the folder or restart Finder." \
    "・3D アイコンは、フォルダを表示し直すと順に出ます。前のアイコンが残るときは、フォルダを開き直すか、Finder を再起動してください。"
fi
