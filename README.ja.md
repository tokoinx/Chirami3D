<img src="docs/icon.png" width="96" alt="">

# Chirami3D

**Finder でスペースキーを押すだけで、3D モデルを確認できます。** `.glb` ・ `.gltf` ・ `.fbx` を選んでスペースキーを押すと、アプリを開かずに、回しながら中身を見られます。

[English README](README.md)

![箱から顔を出す小さなキャラクターを、モデルの情報と操作ボタンとともに表示した画面](docs/preview-ja.png)

名前は ｢チラ見｣ から付けました。

## できること

- ドラッグで回転、スクロールやピンチで拡大・縮小、右ドラッグで平行移動
- アニメーションの再生（複数あれば選べます）
- 三角形数、最大のメッシュ、頂点数、マテリアル数、テクスチャの大きさ、寸法の表示。ゲームエンジンに持ち込む前の確認に使えます
- ワイヤー表示、床の格子、自動回転
- Draco ・ Meshopt ・ KTX2 で圧縮された `.glb` の表示
- ライトモードとダークモードへの対応
- 14 言語の表示（Mac の言語設定に合わせて切り替わります）
- オフラインで動作。表示画面からインターネットへの接続は禁じています

## 必要なもの

- macOS 13 以降（macOS 15 と 26 で自動検査しています）
- Apple のコマンドラインツール（`xcode-select --install`）。Xcode 本体は不要です

## 入れ方

```bash
git clone https://github.com/tokoinx/Chirami3D.git
cd Chirami3D
bash install.sh
```

お使いの Mac で組み立てて、`~/Applications` に入れます。`samples/chirami.glb` で試せます。

更新は、`git pull` のあとに `bash install.sh` をもう一度実行します。取り外しは `bash install.sh uninstall` です。

以前の Peek3D を入れている場合は、先に Peek3D のフォルダで `bash install.sh uninstall` を実行してください。両方あると、どちらが表示されるか決まりません。

## 制約

- `.gltf` は、データを 1 ファイルに埋め込んだものだけ表示できます。クイックルックは選んだファイルしか読めないため、`.bin` や画像が別ファイルのものは表示できません。`.glb` で書き出してください。
- 同じ理由で、`.fbx` の外部テクスチャは表示されません。形は表示します。
- Finder のアイコンは変わりません。

## 表示されないとき

- システム設定で ｢拡張機能｣ を検索し、クイックルックの Chirami3D がオンか確かめる。
- 別の 3D アプリを入れた後なら、`bash install.sh` をもう一度実行する。macOS が `.glb` を見分ける名前が変わることがあり、導入時に調べ直します。
- `qlmanage -p ファイル.glb` で直接開いてみる。
- `pluginkit -m -v -i com.tokoinx.chirami3d.preview` で登録を確かめる。

不具合の報告には、macOS のバージョンと、`mdls -name kMDItemContentType ファイル.glb` の結果を添えてください。

## 安全性

拡張は Apple のサンドボックスの中で動き、選んだファイルしか読めません。`com.apple.security.network.client` という権限は、macOS の表示部品（WKWebView）を起動するために必要なものです。外部への接続は、画面側の設定（Content Security Policy）で禁じています。

## 開発

構成と組み立て方は、[英語の README](README.md#development) にあります。翻訳は `Resources/viewer/locales` に 1 言語 1 ファイルで置いています。日本語と英語以外は AI による訳で、その言語を話す人の確認は受けていません。

## オリジナル版

改名前の、日本語だけの Peek3D は、[`original-ja`](https://github.com/tokoinx/Chirami3D/tree/original-ja) のブランチに残しています。

## ライセンス

[MIT](LICENSE)。含まれるソフトウェアは [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) にあります。
