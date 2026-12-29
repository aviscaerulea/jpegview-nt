# テストの注意点

## テスト画像

- テスト画像を足すか変えるとき、画像を直接編集せず、`fixtures/fixtures-generate.py` を直す
- `fixtures/fixtures-generate.py` を直したとき、実行してテスト画像を作り直す
- 画像は 160x120（`alpha-large.png` だけは 800x600）で、左上が赤、右上が緑、左下が青、右下が黄の 4 区画に塗ってある

## 単体テスト

- 壊れた画像のテストは画像を乱数で壊し、1 画像あたりの回数は `JPEGVIEW_TEST_MUTATIONS`、乱数の種は `JPEGVIEW_TEST_SEED` で変える
- 読み込みが 30 秒で終わらないとき、応答しなくなったとみなして失敗にする

### メモリ破壊の検査

AddressSanitizer（ASan）で単体テストを実行する。VS の AddressSanitizer コンポーネントが必要になる。

- ビルドするとき、先に `task test:app` を実行する
- ASan 版の指定は、`build.bat` に `tests/unit/JPEGViewTests.vcxproj` を渡し、環境変数 `MSBUILD_ARGS` に `/p:Asan=true` を入れる
  - ソリューションに `/p:Asan=true` を付けても、ASan は有効にならない
- 実行するとき、`task test:unit` でなく `tests\out\unit-asan\JPEGViewTests.exe` を起動する
  - ASan の DLL を見つけられるように、MSVC の `bin\Hostx64\x64` を `PATH` に入れる
  - `ASAN_OPTIONS=allocator_may_return_null=1:max_allocation_size_mb=2048:quarantine_size_mb=16` を指定する
  - 指定しないと、Windows の HEIF 拡張による巨大なメモリの要求と、メモリの増加を見るテストが失敗する

## E2E テスト

- exe 一式を一時フォルダーへ写して専用の INI で動かすため、利用者の設定、パラメータ DB、起動中の JPEGView に影響しない
- 応答が 20 秒ないとき、強制終了して失敗にする
- キーを送るとき、前の処理の終了を待ってから送る（切り替え中に届いたキーは製品が捨てるため）
