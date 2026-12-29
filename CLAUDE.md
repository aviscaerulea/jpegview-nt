# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## フォーク元からの変更点

フォーク元: https://github.com/sylikc/jpegview

| コミット | 内容 |
|---|---|
| `c5df10f` | VS2026 (PlatformToolset v145) ビルド対応 |
| `7ab814f` | HEIC 読み込み失敗時に WIC フォールバック追加（libheif 失敗→WIC 再試行） |
| `1747389` | libheif v1.19.8、libavif v1.3.0、dav1d v1.5.1、libde265 v1.0.16 に更新 |
| `c223b7b` | Release\|x64 で AVX2 命令セット有効化（AMD Ryzen 7 9700X 向け最適化） |
| `42d271b` | VS2017 互換ソリューション・プロジェクトファイルを削除 |
| `7a4388a` | .gitignore に CLAUDE.md と UpgradeLog.htm を追加 |
| `90b4a75` | パフォーマンス最適化: スレッドプール上限 16 コア化、AlphaBlendBackground 整数演算化、AVX2 ISA 不整合修正 |
| `6c5b2a7` | 物理コア数検出を CPUID から Windows API（GetLogicalProcessorInformation）に変更（AMD Ryzen 対応） |
| `f6ed9c2` | INI・ドキュメントのコア数記述を修正 |
| `f6ce1a8` | バージョン表記を fork 版に変更、Copyright に 2026 nikai を追加 |
| `abc0fc1` | INI ファイルのコメントを日本語化 |
| `35bc05d` | INI コメントの日本語化改善、デフォルト値変更（IniEditor→system、NavigateWithMouseWheel→true） |
| `c97922f` | サードパーティライブラリ更新: libjpeg-turbo 3.1.3, libpng 1.6.54 (APNG パッチ対応), zlib 1.3.1.2, libwebp 1.6.0, libjxl 0.11.1, libheif 1.21.2, dav1d 1.5.3, LibRaw 0.22.0, lcms2 2.18（libpng、zlib、libwebp、lcms2 は submodule だけの更新で、同梱バイナリは古いままだった。現在の版は下表） |
| `5715140` | パフォーマンス最適化: スレッド数拡大（16→64）、AVIF デコーダ最適化、mimalloc 統合 |
| `d2da9ca` | HEIF デコーダのスレッド並列化追加: libheif の set_max_decoding_threads API で INI 設定の CPUCoresUsed を使用 |
| `86f89af` | CPU コア数検出を論理コア数（ハイパースレッディング含む）に変更: ProcessorMask ビットカウントで論理プロセッサ数を自動検出 |
| `497fec1` | Release\|x64 ビルド最適化設定統一: WICLoader PDB 無効化、JPEGView 最適化オプション追加（StringPooling, FunctionLevelLinking, IntrinsicFunctions, OptimizeReferences, EnableCOMDATFolding）|
| `5a87d08` | mimalloc.lib を git 管理可能ディレクトリに配置: mimalloc\lib64 に配置、LibraryPath に追加してクリーンビルド対応 |
| `90f725c` | Config ディレクトリに language と doc サブディレクトリを導入: strings_*.txt を language/ に、ドキュメントを doc/ に移動、パス参照修正、INI テンプレート CPUCoresUsed コメント更新 |
| `1c20d8e` | SVG/SVGZ サポート追加（lunasvg ベース）: 画面サイズに合わせた高品質レンダリング、gzip 展開対応、日本語フォント自動埋め込み、最大 50MB（x64）/20MB（x86）のファイルサイズ制限 |

### サードパーティライブラリ バージョン比較

| ライブラリ | フォーク元 | 現在（同梱バイナリ） | 主な変更内容 |
|---|---|---|---|
| **libjpeg-turbo** | 2.1.91 | **3.2.2** | メジャーバージョンアップ、パフォーマンス改善、TurboJPEG メモリリーク修正 |
| **libpng-apng** | 1.6.40 | **1.6.59** | CVE 修正多数。APNG パッチは 1.6.59 用。lib と `include/png.h` は必ず同じビルドのものを置く（`PNG_INFO_acTL` の値がずれると APNG が読めなくなる） |
| **zlib** | 1.3 | **1.4** | libpng と同じスクリプトで静的 lib をビルド |
| **libwebp** | 1.3.2 | **1.6.0** | AVX2/SSE2 最適化追加。静的 lib を実際に再ビルド（それまで 1.3.2 のまま出荷） |
| **libjxl** | 0.9-snapshot | **0.13.0** | CVE 修正、デコード性能改善 |
| **brotli**（libjxl 同梱） | 1.0.9 | **1.2.1** | CVE-2026-111497（復号時のバッファオーバーフロー）修正。libjxl `v0.13.0` の submodule 定義どおり |
| **libheif** | 1.19.8 | **1.23.7** | CVE 修正多数（1.23.2〜1.23.3 で critical 3 件を含む）、1.23.4〜1.23.7 で advisory 多数修正（グリッドデコードのデッドロック、iref 再帰、unci 越境読み取りなど）、unci 読み込み高速化 |
| **libde265** | 1.0.16 | **1.1.3** | CVE 8 件修正、x86 デコード約 8% 高速化、民生機 HEIF の VUI 不正値で SPS を拒否する回帰を修正、10bit 超 4:2:0 の未初期化ヒープ出力を修正 |
| **libavif** | 1.3.0 | **1.4.2** | 堅牢性修正、16bit AVIF 対応。dav1d は `-DAVIF_CODEC_DAV1D=SYSTEM` で組み込む（`ON` は無言でデコーダなしになり、AVIF アニメーションが動かない） |
| **dav1d** | 1.5.1 | **1.5.5** | マルチスレッドスケジューリング改善 |
| **LibRaw** | 0.21.1 | **0.22.3** | DNG 1.7 対応追加、TALOS 報告 6 件修正、CVE-2026-88387 ほかハードニング修正 |
| **lcms2** | 2.15 | **2.20** | セキュリティ修正含む、CMake ビルド対応 |
| **lunasvg** | - | **3.5.0** | SVG レンダリングライブラリ（静的リンク、x64 のみ） |
| **plutovg** | - | **1.3.3** | lunasvg の描画部。確保サイズの桁あふれ修正のため、lunasvg 同梱の版でなく単独の submodule を使う |

## ビルド

- **IDE**: Visual Studio 2026
- **PlatformToolset**: 製品の 2 プロジェクト（JPEGView、WICLoader）は v143 固定。v143 を含まない VS2026 系（Build Tools 18 等）では `/p:PlatformToolset=v145` で上書きする（`stdext::hash_map` は `std::unordered_map` へ移行済みで v145 でもビルドできる）。単体テストの `tests/unit/JPEGViewTests.vcxproj` は VS の既定のツールセットを使う
- **GHA ランナー**: `windows-2022` に固定（`windows-latest` は VS2026 のみで v143 を欠く。v145 でのリリースビルドを確認できれば `windows-latest` へ戻せる）
- **ソリューション**: `src/JPEGView.sln`
- **ビルド構成**: Release|x64（当 PC 向け）
- **C++ 標準**: C++17
- **CRT リンケージ**: `/MT`（静的リンク）、プリビルト DLL は `/MD`（動的リンク）
- **命令セット**: Release|x64 で `/arch:AVX2` 有効

サードパーティライブラリの再ビルドが必要な場合は `extras/scripts/build-*.bat` を使用する。NASM、CMake、Python、meson、ninja が必要。

静的 lib（`/MT`）は `/GL` を付けずにビルドする。VS2026 の `/GL` 付き lib は、リリースに使う v143 のリンカで読めない。同梱物の版は、文書でなく lib や DLL の中の版文字列で確かめる。

**重要**: ビルドコマンドは**必ずソリューションファイル（`src/JPEGView.sln`）を指定**すること。プロジェクトファイル（`src/JPEGView/JPEGView.vcxproj`）を直接ビルドすると、`$(SolutionDir)` マクロが正しく展開されず、ポストビルドイベントで「指定されたパスが見つかりません」エラーが発生する。

正しいビルドコマンド例（v143 が入った VS では `/p:PlatformToolset=v145` を省略できる）:
```pwsh
pwsh -Command "Enable-VSDev; msbuild src/JPEGView.sln /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v145 /t:Rebuild /m:8 /v:minimal /nologo"
```

### タスクランナー（go-task）

`Taskfile.yml` で頻出オペレーションをタスクとして定義している。

```bash
task clean                                    # ビルド出力と中間ファイルを削除
task build                                    # Release|x64 リビルド（v145）
task test                                     # 単体テストと E2E テスト（変更のある分だけビルドしてから実行）
task release VERSION=1.3.46.0-20260215.1      # フルリリース（release.ps1 を実行）
```

## テスト

| 種類 | 場所 | 確かめること |
|---|---|---|
| 単体（doctest） | `tests/unit/` | 製品のソースを直接ビルドし、デコード、壊れた画像、EXIF、保存、拡大縮小、ファイル一覧、画像のキャッシュ、フォルダーの監視を確かめる |
| E2E（pytest） | `tests/e2e/` | 見えないデスクトップで実物の `JPEGView.exe` を起動し、キー操作の結果を画面の画素とタイトルで確かめる |

- 実行：`task test`、`task test:unit`、`task test:e2e`。CI は `.github/workflows/test.yml`
- 画像は `tests/fixtures/fixtures-generate.py` が作る。160x120（`alpha-large.png` だけは 800x600）を 4 分割し、左上から赤、緑、青、黄で塗る
- E2E は exe 一式を一時フォルダーへ写して専用の INI で動かすため、利用者の設定、パラメータ DB、起動中の JPEGView に影響しない
- 壊れた画像の単体テストは画像を乱数で壊す。`JPEGVIEW_TEST_MUTATIONS`（1 画像あたりの回数）と `JPEGVIEW_TEST_SEED` で増やせる
- メモリ破壊の検査は `/p:Asan=true` でビルドする（VS の AddressSanitizer コンポーネントが必要）
- 応答しなくなったデコードは、単体テストが 30 秒、E2E が 20 秒で失敗にする
- 切り替え中に届いたキーは製品が捨てるため、E2E のキー送信は前の処理の終了を待ってから行う

### mimalloc 統合

JPEGView は mimalloc メモリアロケータを使用してメモリ割り当てを最適化している。

#### mimalloc のビルド手順

1. **リポジトリのクローン**
   ```bash
   cd D:\project-tmp
   git clone https://github.com/microsoft/mimalloc.git
   cd mimalloc
   ```

2. **CMakeSettings.json の編集**

   `CMakeSettings.json` に以下の x64-Release 構成を追加:
   ```json
   {
     "name": "x64-Release",
     "generator": "Ninja",
     "configurationType": "Release",
     "inheritEnvironments": ["msvc_x64_x64"],
     "buildRoot": "${projectDir}\\out\\build\\${name}",
     "installRoot": "${projectDir}\\out\\install\\${name}",
     "cmakeCommandArgs": "-DMI_OVERRIDE=ON -DMI_BUILD_SHARED=OFF -DMI_BUILD_TESTS=OFF -DMI_BUILD_OBJECT=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded",
     "buildCommandArgs": "",
     "ctestCommandArgs": ""
   }
   ```

   重要なオプション:
   - `MI_OVERRIDE=ON`: malloc/free/new/delete を override
   - `MI_BUILD_SHARED=OFF`: 静的ライブラリとしてビルド
   - `CMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`: `/MT` で静的 CRT リンク

3. **Visual Studio 2026 でビルド**

   VS2026 で `mimalloc` フォルダを開き、x64-Release 構成を選択してビルド。

   出力: `out/build/x64-Release/mimalloc.lib` (約 811KB)

4. **ライブラリのコピー**
   ```bash
   cp D:/project-tmp/mimalloc/out/build/x64-Release/mimalloc.lib \
      src/JPEGView/mimalloc/lib64/
   ```

#### JPEGView への統合（完了済み）

`src/JPEGView/JPEGView.vcxproj` の Release|x64 構成に以下が追加済み:

- **AdditionalDependencies**: `plutovg.lib;lunasvg.lib;mimalloc.lib;...`
- **AdditionalOptions**: `/INCLUDE:mi_version`（override 機能を有効化）

リンカーは `LibraryPath` に追加した `$(ProjectDir)mimalloc\lib64`（`src/JPEGView/mimalloc/lib64/`）から mimalloc.lib を見つける。

## アーキテクチャ

### プロジェクト構成

| プロジェクト | 出力 | 役割 |
|---|---|---|
| JPEGView | EXE | メインアプリケーション（画像ビューア） |
| WICLoader | DLL (delay-load) | Windows Imaging Component 経由のフォールバックデコーダ |

### 画像読み込みパイプライン

```
ユーザがファイルを開く
  → FileList（ディレクトリ列挙）
  → JPEGProvider（キャッシュ管理 + 先読み）
  → ImageLoadThread（非同期ワーカースレッド）
  → GetImageFormat()：マジックバイトで形式判定（決まらない形式は拡張子で判定）
  → ProcessRead*Request()：形式別デコード関数にディスパッチ
  → CJPEGImage 生成（生ピクセル + EXIF メタデータ）
  → WM_IMAGE_LOAD_COMPLETED → MainDlg に通知
  → GetDIB()：表示時にオンデマンドで画像処理（SIMD 最適化）
```

### 形式別デコーダ（Format Wrappers）

各形式は専用ラッパーで分離されている。プリビルト DLL は delay-load で必要時のみロードされる。

| ラッパー | ライブラリ | 対応形式 | delay-load |
|---|---|---|---|
| TJPEGWrapper | libjpeg-turbo | JPEG | No（静的リンク） |
| PNGWrapper | libpng-apng | PNG, APNG | No（静的リンク） |
| WEBPWrapper | libwebp | WebP | No（静的リンク） |
| JXLWrapper | libjxl | JPEG XL | Yes |
| HEIFWrapper | libheif + libde265 | HEIF/HEIC | Yes |
| AVIFWrapper | libavif + dav1d | AVIF | Yes |
| RAWWrapper | LibRaw | Camera RAW | Yes |
| SvgReader | lunasvg + zlib | SVG, SVGZ | No（静的リンク） |
| PsdReader | 独自実装 | PSD/PSB | No |
| ReaderBMP/TGA | 独自実装 | BMP, TGA | No |

### フォールバックチェーン

デコード失敗時のフォールバック先:

- **HEIF**: libheif → **WIC**（`ProcessReadWICRequest`）
- **AVIF**: libavif → libheif → WIC
- **JPEG**: TurboJpeg → GDI+
- **BMP**: CReaderBMP → GDI+
- **PNG**: libpng → GDI+
- **PSD**: PsdReader → 埋め込みサムネイル
- **TGA、WebP、JXL、QOI、SVG、RAW、WIC**: 別デコーダへのフォールバックなし

GIF、TIFF、不明な形式は最初から GDI+ で読む。

### 主要コンポーネント

| ファイル | 役割 |
|---|---|
| `JPEGView.cpp` | エントリポイント、コマンドライン解析、単一インスタンス制御 |
| `MainDlg.cpp/h` | メインウィンドウ（WTL ベース）、メッセージルーティング |
| `JPEGProvider.cpp/h` | 画像キャッシュ（LRU）と非同期読み込みオーケストレーション |
| `ImageLoadThread.cpp/h` | 非同期画像読み込みスレッド、形式判定とディスパッチ |
| `JPEGImage.cpp/h` | デコード済み画像の中核クラス（ピクセルデータ + メタデータ） |
| `BasicProcessing.cpp/h` | SIMD 最適化ピクセル処理（SSE2/AVX2） |
| `SettingsProvider.cpp/h` | INI ファイル設定管理 |
| `FileList.cpp/h` | ディレクトリファイル列挙・ソート |

### UI フレームワーク

Windows Template Library (WTL) ベース。`Panel` / `PanelMgr` による UI パネル管理システムで、画像処理・回転・クロップ・傾き補正等のパネルを制御する。

### スレッドモデル

- `ImageLoadThread`（`CWorkThread` 派生）で非同期画像読み込み
- アニメーションのデコーダは `ImageLoadThread` ごとに 1 つ持ち、スレッド間で共有しない。`JPEGProvider` は同じファイルの要求を同じスレッドへ割り当てる
- 終了時に 10 秒待っても止まらないスレッドは、オブジェクトを解放せずプロセスの終了に任せる
- `ProcessingThreadPool` で論理コア数分の並列画像処理（上限 64、INI で設定可能）
- AVIF デコーダのスレッド数も INI 設定値を使用（`CPUCoresUsed`）
- HEIF デコーダのタイル並列数も INI 設定値を使用（`CPUCoresUsed`。C++ ラッパから消えた設定 API を C API `heif_context_set_max_decoding_threads` で呼ぶ）
- アルファブレンド処理の並列化（WebP/PNG/JXL/AVIF/HEIF/QOI 共通の `AlphaBlendBackgroundParallel`、10 万ピクセル以上で最大 8 スレッド）
- 先読みバッファリング（INI 設定 `ReadAheadBuffers` で 2～8 バッファ、デフォルト 5）

### パフォーマンス最適化

JPEGView の高速表示は以下 6 層の最適化技術の組み合わせで実現されている。

#### 1. SIMD 最適化（SSE2/AVX2）

**対象ファイル**: `BasicProcessing.cpp`, `ApplyFilterAVX.cpp`

- **畳み込みフィルタ**: SSE2 で 8 ピクセル、AVX2 で 16 ピクセルを同時処理
- **固定小数点演算**: 14bit 精度の整数演算で浮動小数点を回避
- **32×32 ブロック回転**: キャッシュヒット率を最大化するブロック単位処理
- **リサイズ + 90 度回転**: X/Y 両方向を同じ Y 方向ループで処理し SIMD を最大活用

高品質リサンプリング (`SampleDown_HQ_SIMD`) は以下の 4 ステップ:
1. RGB DIB → `CXMMImage` (チャネル分離 + 16bit int 変換)
2. Y 方向フィルタリング (`ApplyFilter_AVX` で 16 ピクセル並列)
3. 90 度回転 (`Rotate()` ブロック単位)
4. X 方向フィルタリング (= 回転後の Y 方向) + 回転して DIB に戻す

#### 2. マルチスレッド並列処理

**対象ファイル**: `ProcessingThreadPool.cpp`, `AVIFWrapper.cpp`

- **ストリップ分割**: 画像を水平ストリップに分割し、論理コア数 - 1 のワーカースレッド + 呼び出し元スレッドで並列処理
- **スレッド数上限**: INI 設定 `CPUCoresUsed` で最大 64 まで設定可能（デフォルト: 自動検出された論理コア数）
- **AVIF デコーダ並列化**: libavif/dav1d のデコードスレッド数も INI 設定値を使用（従来はハードコード 256）
- **最小ピクセル閾値**: 10 万ピクセル未満または高さ 12 以下はシングルスレッド（オーバーヘッド回避）
- **キャッシュ最適化**: ストリップあたり最大 10 万ピクセルに制限し、L2/L3 キャッシュに収まるサイズを維持
- **アラインメント**: AVX2 は 16 ピクセル境界、SSE は 8 ピクセル境界でストリップ高を調整

並列化対象: HQ リサイズ、LDC、ガウスフィルタ、アンシャープマスク、HQ 回転、台形補正、AVIF デコード、透過形式のアルファブレンド

#### 3. 先読みバッファリング

**対象ファイル**: `JPEGProvider.cpp`

- **設定可能なバッファ数**: INI 設定 `ReadAheadBuffers`（2～8、デフォルト 5）で先読みバッファ数を動的に制御
- **双方向先読み**: 空きバッファを進行方向 75%・逆方向 25% に配分し、方向転換時の応答性を向上
- **方向制御**: FORWARD（次の画像）/BACKWARD（前の画像）/TOGGLE（2 画像間切り替え）で先読み方向を制御
- **バンドル先読み**: `StartNewRequestBundle()` で次/前の複数画像を一括で非同期ロード開始
- **事前処理**: 先読みスレッド上でデコードだけでなくリサイズ+画像処理まで実行し、表示用 DIB を準備完了状態にする
- **キャッシュ保持**: 方向転換時も先読みキャッシュを保持（TOGGLE では先読み済みの未使用画像も削除候補に含め、バッファ数を超えた分だけ古い順に削除）

#### 4. 非同期画像読み込み

**対象ファイル**: `ImageLoadThread.cpp`

- **非同期キュー**: `ProcessAsync()` でリクエストを非同期キューに投入、ワーカースレッドで処理
- **マジックバイト判定**: 最初の 16 バイトで画像フォーマットを判定し、決まらない形式（TGA、SVG、WIC 対象、CR3 以外の RAW など）は拡張子で判定
- **完了通知**: `WM_IMAGE_LOAD_COMPLETED` メッセージポストまたは `WaitForSingleObject` でブロック待機

#### 5. LRU キャッシュ

**対象ファイル**: `JPEGProvider.cpp`

- **タイムスタンプ管理**: 各画像アクセスごとにタイムスタンプを付与
- **LRU 除去**: `RemoveUnusedImages()` でタイムスタンプ最古の未使用画像から除去
- **バッファ数管理**: 先読み用に 1 バッファ分を空ける（TOGGLE を除く）
- **OOM 対策**: メモリ不足時は `FreeAllPossibleMemory()` で全キャッシュを解放して再試行

#### 6. GetDIB() オンデマンド処理

**対象ファイル**: `JPEGImage.cpp`

- **2 段階キャッシュ**: `m_pDIBPixels`（リサンプリング済み）と `m_pDIBPixelsLUTProcessed`（LUT 適用済み）
- **パラメータ変更検出**: 幾何パラメータ（サイズ、オフセット、回転）と画像処理パラメータ（シャープネス等）の変更を検出
- **LUT のみ再適用**: コントラスト/ガンマ/彩度のみ変更された場合は LUT テーブル参照のみ再適用（リサンプリングの数十倍高速）
- **パンニング最適化**: スクロール時は既存 DIB の再利用可能部分をコピーし、新規表示領域のみリサンプリング

**処理の優先順位**:
1. キャッシュヒット → 即返却
2. パンのみ → `ResampleWithPan()` で差分リサンプリング
3. LUT のみ変更 → `ApplyCorrectionLUTandLDC()` のみ再適用
4. 全て無効化 → `Resample()` でフルリサンプリング (SIMD+並列処理)

#### 最適化の連携

これら 6 層の最適化が連携することで、大画像でもスムーズな表示切り替えとリアルタイムのパン/ズーム/色調調整を実現している。特に先読み+非同期処理+事前 GetDIB により、次の画像に切り替えた瞬間に既にリサイズ済み DIB が準備完了しているという点が高速表示の核心だ。

さらに、**mimalloc メモリアロケータ**の統合により、頻繁なメモリ割り当て・解放（画像バッファ、SIMD 処理用一時バッファ等）のオーバーヘッドが削減され、マルチスレッド環境でのメモリアロケーション競合も最小化されている。

## サードパーティライブラリ

プリビルト DLL は `src/JPEGView/` の `lib*`、`lcms2`、`msvcrt`（VC ランタイム）ディレクトリに格納。VC ランタイムを除くソースは `extras/third_party/` に git submodule として管理。

ビルドスクリプトは `extras/scripts/build-*.bat`（要: NASM, CMake, Python, meson, ninja, VS）。

## 設定

- **設定ファイル**: `JPEGView.ini`（ポータブルまたはシステムディレクトリ）
- **キーマップ**: `KeyMap.txt`
- **ローカライズ**: 28 言語対応（`strings_*.txt`）
