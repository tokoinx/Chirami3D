# Peek3D

Finder で .glb ・ .gltf ・ .fbx を選び、スペースキーを押すと、3D のまま中身を確認できるクイックルック拡張です。macOS 13 以降で動くように作っています。

## 入れ方

ターミナルで、このフォルダに移動して実行します。

    bash install.sh

~/Applications に Peek3D.app が入ります。取り外しは次のとおりです。

    bash install.sh uninstall

## 操作

- ドラッグ：回す
- スクロール、ピンチ：拡大、縮小
- 右ドラッグ：平行移動
- 下のボタン：動きの再生、自動回転、ワイヤー、床、情報、視点を戻す

## できること、できないこと

- Draco ・ Meshopt ・ KTX2 で圧縮された .glb も表示します。
- .gltf は、データを 1 ファイルに埋め込んだものだけ表示できます。.bin や画像が別ファイルのものは、クイックルックが選んだファイルしか読めないため表示できません。
- .fbx の外部テクスチャも同じ理由で読めません。形は表示します。
- Finder のアイコン（サムネイル）は変わりません。
- 外部との通信はしません。network.client という権限は、macOS の表示部品（WKWebView）を起動するために必要なもので、画面側の設定（CSP）で外部への接続を禁じています。

## 表示されないとき

1. システム設定で ｢拡張機能｣ を検索し、クイックルックの Peek3D がオンか確かめる。
2. 種類名を確かめる：mdls -name kMDItemContentType ファイル.glb
3. 登録を確かめる：pluginkit -m -v -i com.tokoinx.peek3d.preview
4. 直接開いてみる：qlmanage -p ファイル.glb
5. 別の 3D アプリを入れた後に出なくなったら、install.sh をもう一度実行する（種類名を調べ直します）。

## 構成

- Sources/PreviewViewController.swift：スペースキーで呼ばれる拡張
- Sources/ModelView.swift：表示部品（拡張とアプリで共用）
- Sources/main.swift：アプリ本体
- web/viewer.js：3D 表示の元のコード。直したら web で npm install と npm run build
- Resources/viewer：組み立て済みの表示部分

## 使用しているもの

- three.js（MIT、LICENSE-three.txt）
- Draco、Basis Universal のデコーダー（Apache License 2.0）
