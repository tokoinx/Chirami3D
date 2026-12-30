<img src="docs/icon.png" width="96" alt="">

# Chirami3D

**アプリを開かずに、Finder や Windows のエクスプローラーで 3D モデルを確認できます。** Mac ではスペースキー、Windows ではプレビュー ウィンドウで、`.glb` ・ `.gltf` ・ `.fbx` を回しながら見られます。ファイルのアイコンも 3D の絵になります。

[English README](README.md)

![箱から顔を出す小さなキャラクターを、モデルの情報と操作ボタンとともに表示した画面](docs/preview-ja.png)

名前は ｢チラ見｣ から付けました。

## できること

- ファイルのアイコンを、3D の絵で表示
- ドラッグで回転、スクロールやピンチで拡大・縮小、右ドラッグで平行移動
- アニメーションの再生（複数あれば選べます）
- 三角形数、最大のメッシュ、頂点数、マテリアル数、テクスチャの大きさ、寸法の表示。ゲームエンジンに持ち込む前の確認に使えます
- ワイヤー表示、床の格子、自動回転
- Draco ・ Meshopt ・ KTX2 で圧縮された `.glb` の表示
- ライトモードとダークモードへの対応
- 14 言語の表示（OS の言語設定に合わせて切り替わります）
- macOS と Windows に対応し、オフラインで動作。表示画面からインターネットへの接続は禁じています

## 必要なもの

**macOS**

- macOS 11 以降。Apple シリコンと Intel の両方。自動検査は macOS 15 と 26 で行っています。Intel の検査機にはグラフィック機能がないため、プレビューは次に述べる静止画だけを確かめています
- macOS 11 と 12 は、実機では試していません。当時のコンパイラと Safari の部品を使って、コードを検査しています。macOS 11 ではアプリから WebGL 2 を使えないため、スペースキーのプレビューは静止画になる見込みです
- Apple のコマンドラインツール（無料）。無ければ、導入の途中で案内します。Xcode 本体は不要です

**Windows**

- 64 ビットの Windows 10（バージョン 1809）以降。Intel ・ AMD ・ ARM のどれでも使えます。自動検査は、Windows Server 2025 と ARM 版 Windows 11 で行っています
- プレビューには Microsoft Edge WebView2 ランタイム。Windows 11 には最初から入っています

**Windows パソコンや、macOS 11 ・ 12 の Mac をお持ちの方へ：**[動いたかどうかを教えてください](https://github.com/tokoinx/Chirami3D/issues/new?template=report-ja.yml)。1 分ほどで終わり、｢動いた｣ という報告だけでも助かります。

## 入れ方

### macOS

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

### Windows

次の 1 行を PowerShell に貼り付け、番号を選びます。管理者の権限は要りません。

```powershell
irm https://raw.githubusercontent.com/tokoinx/Chirami3D/main/windows/install.ps1 | iex
```

```
  [1] すべて入れる（おすすめ）
  [2] プレビュー ウィンドウだけ
  [3] エクスプローラーの 3D アイコンだけ
  [4] 取り外す
  [5] やめる
```

エクスプローラーで `.glb` を選び、**Alt + P** を押すと、プレビュー ウィンドウが開きます。更新、入れる機能の変更、取り外しも、同じ 1 行でできます。

![3D モデルのアイコンと、プレビュー ウィンドウのキャラクターを表示したエクスプローラー](docs/explorer.png)

ファイルは[最新のリリース](https://github.com/tokoinx/Chirami3D/releases/latest)から取得し、`%LOCALAPPDATA%\Programs\Chirami3D` に入れます。デジタル署名はありません。

## 制約

- Windows では、スペースキーを押しても表示されません。プレビュー ウィンドウを使ってください。
- `.gltf` は、データを 1 ファイルに埋め込んだものだけ表示できます。プレビューは選んだファイルしか読めないため、`.bin` や画像が別ファイルのものは表示できません。`.glb` で書き出してください。
- 同じ理由で、`.fbx` の外部テクスチャは表示されません。形は表示します。
- アイコンは静止画です。300 MB を超えるファイルは、通常のアイコンのままです。KTX2 のテクスチャは、アイコンでは単色で表示します。

## 表示されないとき

### macOS

- システム設定で ｢拡張機能｣ を検索し、クイックルックの Chirami3D がオンか確かめる。
- 大きなファイルが多いフォルダでは、最初だけアイコンが順に出ます。一度出たものは macOS が覚えます。
- 前のアイコンが残るときは、フォルダを開き直すか、Finder を再起動する。
- 別の 3D アプリを入れた後なら、もう一度導入する。macOS が `.glb` を見分ける名前が変わることがあり、導入時に調べ直します。
- `qlmanage -p ファイル.glb` で直接開いてみる。
- `pluginkit -m -v -i com.tokoinx.chirami3d.preview` で登録を確かめる（アイコンは末尾を `thumbnail` にする）。

不具合の報告には、macOS のバージョンと、`mdls -name kMDItemContentType ファイル.glb` の結果を添えてください。

### Windows

- アイコンが出ないときは、フォルダー オプションの ｢表示｣ で、｢常にアイコンを表示し、縮小版は表示しない｣ をオフにし、フォルダーを開き直す。
- プレビューに WebView2 が必要と出たら、無料の [WebView2 ランタイム](https://developer.microsoft.com/microsoft-edge/webview2/)を入れる。
- 管理者として動いているエクスプローラーでは、アイコンが出ません。Windows が、利用者ごとに入れたアプリを無視するためです。

不具合の報告には、Windows のバージョンと、プレビューに出たコードを添えてください。

## 安全性

macOS では、拡張は Apple のサンドボックスの中で動き、表示するファイルしか読めません。`com.apple.security.network.client` という権限は、macOS の表示部品（WKWebView）を起動するために必要なものです。Windows では、プレビューは Windows 標準の専用プログラムの中で、最も低い権限で動きます。どちらも、外部への接続は、画面側の設定（Content Security Policy）で禁じています。

## 開発

構成と組み立て方は、[英語の README](README.md#development) にあります。翻訳は `Resources/viewer/locales` に 1 言語 1 ファイルで置いています。日本語と英語以外は AI による訳で、その言語を話す人の確認は受けていません。

## オリジナル版

改名前の、日本語だけの Peek3D は、[`original-ja`](https://github.com/tokoinx/Chirami3D/tree/original-ja) のブランチに残しています。

## ライセンス

[MIT](LICENSE)。含まれるソフトウェアは [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) にあります。
