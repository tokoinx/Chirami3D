<img src="docs/icon.png" width="96" alt="">

# Chirami3D

**アプリを開かずに、Finder で 3D モデルを確認できます。** `.glb` ・ `.gltf` ・ `.fbx` を選んでスペースキーを押すと、回しながら中身を見られます。`.glb` と `.gltf` は、アイコンも 3D の絵になります。

[English README](README.md)

![箱から顔を出す小さなキャラクターを、モデルの情報と操作ボタンとともに表示した画面](docs/preview-ja.png)

名前は ｢チラ見｣ から付けました。

## できること

- `.glb` と `.gltf` の Finder アイコンを、3D の絵で表示
- ドラッグで回転、スクロールやピンチで拡大・縮小、右ドラッグで平行移動
- アニメーションの再生（複数あれば選べます）
- 三角形数、最大のメッシュ、頂点数、マテリアル数、テクスチャの大きさ、寸法の表示。ゲームエンジンに持ち込む前の確認に使えます
- ワイヤー表示、床の格子、自動回転
- Draco ・ Meshopt ・ KTX2 で圧縮された `.glb` のプレビュー
- ライトモードとダークモードへの対応
- 14 言語の表示（Mac の言語設定に合わせて切り替わります）
- オフラインで動作。表示画面からインターネットへの接続は禁じています

## 必要なもの

- macOS 13 以降。Apple シリコンと Intel の両方（macOS 15 と 26 で自動検査しています。Intel では、スペースキーのプレビューの描画だけ検査できていません）
- Apple のコマンドラインツール（無料）。無ければ、導入の途中で案内します。Xcode 本体は不要です

## 入れ方

次の 1 行をターミナルに貼り付け、番号を選びます。

```bash
/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/tokoinx/Chirami3D/main/get.sh)"
```

```
  [1] すべて入れる（おすすめ）
  [2] スペースキーのプレビューだけ
  [3] Finder の 3D アイコンだけ
  [4] 取り外す
  [5] やめる
```

お使いの Mac で組み立てて、`~/Applications` に入れます。更新、入れる機能の変更、取り外しも、同じ 1 行でできます。

先にコードを確かめたい場合は、次の方法で入れます。

```bash
git clone https://github.com/tokoinx/Chirami3D.git
cd Chirami3D
bash install.sh
```

`install.sh` の後に `all` ・ `preview` ・ `icons` ・ `uninstall` のどれかを付けると、メニューを省けます。`samples/chirami.glb` で試せます。

以前の Peek3D が残っている場合は、取り外すかどうかを途中で確認します。両方あると競合するため、取り外してください。

## 制約

- `.gltf` は、データを 1 ファイルに埋め込んだものだけ表示できます。クイックルックは選んだファイルしか読めないため、`.bin` や画像が別ファイルのものは表示できません。`.glb` で書き出してください。
- 同じ理由で、`.fbx` の外部テクスチャは表示されません。形は表示します。
- アイコンは静止画です。`.fbx`、Draco や Meshopt で圧縮されたファイル、300 MB を超えるファイルは、通常のアイコンのままです。KTX2 のテクスチャは、単色で表示します。

## 表示されないとき

- システム設定で ｢拡張機能｣ を検索し、クイックルックの Chirami3D がオンか確かめる。
- 大きなファイルが多いフォルダでは、最初だけアイコンが順に出ます。一度出たものは macOS が覚えます。
- 前のアイコンが残るときは、フォルダを開き直すか、Finder を再起動する。
- 別の 3D アプリを入れた後なら、もう一度導入する。macOS が `.glb` を見分ける名前が変わることがあり、導入時に調べ直します。
- `qlmanage -p ファイル.glb` で直接開いてみる。
- `pluginkit -m -v -i com.tokoinx.chirami3d.preview` で登録を確かめる（アイコンは末尾を `thumbnail` にする）。

不具合の報告には、macOS のバージョンと、`mdls -name kMDItemContentType ファイル.glb` の結果を添えてください。

## 安全性

拡張は Apple のサンドボックスの中で動き、表示するファイルしか読めません。`com.apple.security.network.client` という権限は、macOS の表示部品（WKWebView）を起動するために必要なものです。外部への接続は、画面側の設定（Content Security Policy）で禁じています。

## 開発

構成と組み立て方は、[英語の README](README.md#development) にあります。翻訳は `Resources/viewer/locales` に 1 言語 1 ファイルで置いています。日本語と英語以外は AI による訳で、その言語を話す人の確認は受けていません。

## オリジナル版

改名前の、日本語だけの Peek3D は、[`original-ja`](https://github.com/tokoinx/Chirami3D/tree/original-ja) のブランチに残しています。

## ライセンス

[MIT](LICENSE)。含まれるソフトウェアは [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) にあります。
