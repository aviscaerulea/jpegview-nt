#!/usr/bin/env python3
# vim: set ft=python ff=unix fenc=utf-8 ts=4 sw=4 sts=4 et :
# ==================================================
# 表示、移動、終了の E2E テスト
# 画像は 160x120 を 4 分割し、左上から赤、緑、青、黄で塗ってある。
#
# 引数: なし（pytest から実行する）
# ==================================================

import itertools
import shutil
import time

import pytest

from conftest import FIXTURE_DIR
from desktop import VK_DOWN, VK_ESCAPE, VK_LEFT, VK_RIGHT

RED, GREEN, BLUE, YELLOW = COLORS = [(200, 30, 30), (30, 160, 60), (30, 60, 200), (230, 210, 40)]
QUADRANT_CENTERS = [(-40, -30), (40, -30), (-40, 30), (40, 30)]

STILL_IMAGES = [
    "baseline.jpg", "progressive.jpg", "exif-rotated.jpg", "rgb.png", "palette.png", "static.gif",
    "rgb24.bmp", "palette8.bmp", "lzw.tif", "raw.tga", "rle.tga", "rle.psd", "rgb.qoi", "lossy.webp", "lossless.webp",
    "still.jxl", "still.avif", "still.heic", "lossless.jxr", "bayer.dng", "plain.svg", "plain.svgz",
]
ANIMATIONS = ["animated.png", "animated-default-image.png", "animated.gif", "animated.webp", "animated.jxl", "animated.avif"]
CORRUPTIBLE = sorted(path.name for path in FIXTURE_DIR.iterdir() if path.suffix != ".py")


def matches(actual, expected, tolerance):
    actual, expected = sum(actual, ()), sum(expected, ())
    return len(actual) == len(expected) and all(abs(a - e) <= tolerance for a, e in zip(actual, expected))


def wait_colors(app, expected, tolerance=20):
    app.wait_until(
        lambda: f"4 区画が {expected}（今は {app.colors(QUADRANT_CENTERS)}）",
        lambda: matches(app.colors(QUADRANT_CENTERS), expected, tolerance),
    )


@pytest.mark.parametrize("name", STILL_IMAGES)
def test_画像を開くと元の色で表示し_Escape_で終了する(launch, folder, name):
    app = launch(folder(name))
    app.wait_title(name)
    wait_colors(app, COLORS, tolerance=40 if name == "bayer.dng" else 20)
    assert app.quit() == 0


def wait_all_frames(app):
    for shift in range(3):
        wait_colors(app, COLORS[shift:] + COLORS[:shift])


def assert_frozen(app, title=""):
    time.sleep(0.3)  # 止める前のフレームの描画が終わるのを待つ
    first = app.colors(QUADRANT_CENTERS, title)
    deadline = time.monotonic() + 1
    while time.monotonic() < deadline:
        colors = app.colors(QUADRANT_CENTERS, title)
        assert matches(colors, first, 5), f"表示が {first} から {colors} に変わった"
        time.sleep(0.05)


@pytest.mark.parametrize("name", ANIMATIONS)
def test_アニメーションを自動で再生し_Escape_の_1_回目で止めて_2_回目で終了する(launch, folder, name):
    app = launch(folder(name))
    app.wait_title(name)
    wait_all_frames(app)
    app.press(VK_ESCAPE)
    assert_frozen(app)
    assert app.quit() == 0


def test_アニメーションの並ぶフォルダーを移動しても_どれも全フレームを再生する(launch, folder):
    paths = [folder(name, f"{i}{FIXTURE_DIR.joinpath(name).suffix}") for i, name in enumerate(ANIMATIONS)]
    app = launch(paths[0])
    for path in paths:
        app.wait_title(path.name)
        wait_all_frames(app)
        app.press(VK_RIGHT)
    app.wait_title(paths[0].name)
    app.press(VK_ESCAPE)
    assert app.quit() == 0


def test_左右のキーで前後の画像へ移動し_末尾の次は先頭に戻る(launch, folder):
    first = folder("rgb.png", "1.png")
    folder("lossy.webp", "2.webp")
    folder("still.jxl", "10.jxl")
    app = launch(first)
    app.wait_title("1.png")
    for key, name in [(VK_RIGHT, "2.webp"), (VK_RIGHT, "10.jxl"), (VK_RIGHT, "1.png"), (VK_LEFT, "10.jxl")]:
        app.press(key)
        app.wait_title(name)
        wait_colors(app, COLORS)
    assert app.quit() == 0


def test_自動終了を指定したスライドショーは_最後の画像の後に正常終了する(launch, folder):
    app = launch(folder("rgb.png"), "/autoexit", WrapAroundFolder="false")
    wait_colors(app, COLORS)
    app.press(ord("1"))  # 1 秒間隔のスライドショー
    assert app.wait_exit() == 0


def test_下キーで時計回りに_90_度回転する(launch, folder):
    app = launch(folder("rgb.png"))
    wait_colors(app, COLORS)
    app.press(VK_DOWN)
    wait_colors(app, [BLUE, RED, YELLOW, GREEN])
    assert app.quit() == 0


def break_header(path):
    data = bytearray(path.read_bytes())
    data[16] = 0xFF
    path.write_bytes(data)
    return path


def press_and_leave(app, key, name):
    """name の画像から移動する。読めない画像では、移動先のファイル名がタイトルに出ない"""
    app.press(key)
    app.wait_until(lambda: f"タイトルから {name} が消える（今は {app.title()!r}）", lambda: name not in app.title())


def test_ヘッダーの壊れた_PNG_を開いても_Escape_で終了する(launch, folder):
    app = launch(break_header(folder("rgb.png", "broken.png")))
    app.wait_until(lambda: "ウィンドウの表示", app.title)
    assert app.quit() == 0


def test_ヘッダーの壊れた_PNG_が同じフォルダーにあっても移動と終了ができる(launch, folder):
    first = folder("rgb.png", "1.png")
    break_header(folder("rgb.png", "2.png"))
    folder("animated.png", "3.png")
    folder("still.jxl", "4.jxl")
    app = launch(first)
    wait_colors(app, COLORS)
    press_and_leave(app, VK_RIGHT, "1.png")
    app.press(VK_RIGHT)
    app.wait_title("3.png")
    app.press(VK_RIGHT)
    app.wait_title("4.jxl")
    wait_colors(app, COLORS)
    assert app.quit() == 0


@pytest.mark.parametrize("name", CORRUPTIBLE)
def test_途中で切れた画像を通り過ぎて次の画像を表示する(launch, folder, name):
    first = folder("rgb.png", "1.png")
    broken = folder(name, f"2{FIXTURE_DIR.joinpath(name).suffix}")
    data = broken.read_bytes()
    broken.write_bytes(data[:len(data) // 2])
    folder("still.jxl", "3.jxl")
    app = launch(first)
    wait_colors(app, COLORS)
    press_and_leave(app, VK_RIGHT, "1.png")
    app.press(VK_RIGHT)
    app.wait_title("3.jxl")
    wait_colors(app, COLORS)
    assert app.quit() == 0


def displayed_colors(app, name):
    """name の画像の 4 区画が互いに違う色で表示されるまで待ち、その色を返す"""
    app.wait_title(name)
    return app.wait_until(
        lambda: f"4 区画が互いに違う色（今は {app.colors(QUADRANT_CENTERS)}）",
        lambda: (colors := app.colors(QUADRANT_CENTERS))
        and not any(matches([a], [b], 5) for a, b in itertools.combinations(colors, 2))
        and colors,
    )


def test_モノクロの_RAW_は_埋め込みの色プロファイルを使う設定でも同じ色で表示する(launch, folder):
    path = folder("mono-icc.dng")
    app = launch(path)
    expected = displayed_colors(app, path.name)
    assert app.quit() == 0
    app = launch(path, UseEmbeddedColorProfiles="true")
    app.wait_title(path.name)
    wait_colors(app, expected)
    assert app.quit() == 0


# 何もしないコマンドを実行した後に、表示中の画像を再読み込みする Q キー
RELOAD_COMMAND = {
    "UserCmd0": "\"KeyCode: Q Cmd: 'cmd /c exit' HelpText: 'Q\\tReload' Flags: 'WaitForTerminate NoWindow ReloadCurrent'\""
}


def test_読み込めなかった画像は_ファイルを直して再読み込みすると表示する(launch, folder):
    path = folder("rgb.png", "broken.png")
    path.write_bytes(b"\0")
    app = launch(path, **RELOAD_COMMAND)
    app.wait_until(lambda: "ウィンドウの表示", app.title)
    path.write_bytes(FIXTURE_DIR.joinpath("rgb.png").read_bytes())
    app.press(ord("Q"))
    wait_colors(app, COLORS)
    assert app.quit() == 0


def test_書き換えたアニメーションを再読み込みすると_新しい内容を表示する(launch, folder):
    path = folder("animated.webp")
    app = launch(path, **RELOAD_COMMAND)
    app.wait_title(path.name)
    wait_all_frames(app)
    path.write_bytes(FIXTURE_DIR.joinpath("lossless.webp").read_bytes())
    app.press(ord("Q"))
    wait_colors(app, COLORS)
    deadline = time.monotonic() + 1
    while time.monotonic() < deadline:
        colors = app.colors(QUADRANT_CENTERS)
        assert matches(colors, COLORS, 20), f"古いアニメーションの再生が続いている：{colors}"
        time.sleep(0.05)
    assert app.quit() == 0


def test_先読みで次のフォルダーを調べても_表示中の画像の書き換えを反映する(launch, folder):
    path = folder("rgb.png", "1.png")
    (folder.path / "sub").mkdir()
    folder("rgb.png", "sub/2.png")
    app = launch(path, FolderNavigation="LoopSubFolders", ReloadWhenDisplayedImageChanged="true")
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    time.sleep(1)  # 先読みが次のフォルダーを調べ終えるのを待つ
    shutil.copyfile(FIXTURE_DIR / "alpha.png", path)
    wait_colors(app, [tuple(c * 128 // 255 for c in color) for color in COLORS], tolerance=10)
    assert app.quit() == 0


def test_サイズ変更のダイアログを開いている間に画像が壊れても_閉じるまで反映せず_OK_で異常終了しない(launch, folder):
    path = folder("rgb.png", "1.png")
    app = launch(path, ReloadWhenDisplayedImageChanged="true")
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("E"))
    app.wait_window("Resize Image")
    path.write_bytes(b"\0")
    time.sleep(2)  # 書き換えの通知が処理されるのを待つ
    colors = app.colors(QUADRANT_CENTERS, "JPEGView-nt")
    assert matches(colors, COLORS, 20), f"ダイアログを開いている間に再読み込みした：{colors}"
    app.command("Resize Image", 1)  # IDOK
    app.wait_closed("Resize Image")
    app.wait_closed(path.name)  # 壊れた内容を読むと、タイトルからファイル名が消える
    assert app.quit() == 0


def test_スライドショー中にサイズ変更のダイアログを開くと_画像が切り替わらない(launch, folder):
    path = folder("rgb.png", "1.png")
    folder("alpha.png", "2.png")
    app = launch(path)
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("2"))  # 2 秒間隔のスライドショー
    app.press(ord("E"))
    app.wait_window("Resize Image")
    deadline = time.monotonic() + 3
    while time.monotonic() < deadline:
        colors = app.colors(QUADRANT_CENTERS, "JPEGView-nt")
        assert matches(colors, COLORS, 20), f"ダイアログを開いている間に画像が切り替わった：{colors}"
        time.sleep(0.05)
    app.command("Resize Image", 2)  # IDCANCEL
    app.wait_closed("Resize Image")
    assert app.quit() == 0


def test_アニメーションの再生中にサイズ変更のダイアログを開くと_再生が止まり_閉じた後も再開しない(launch, folder):
    app = launch(folder("animated.png"))
    app.wait_title("animated.png")
    wait_all_frames(app)
    app.press(ord("E"))
    app.wait_window("Resize Image")
    assert_frozen(app, "JPEGView-nt")
    app.command("Resize Image", 1)  # IDOK
    app.wait_closed("Resize Image")
    assert_frozen(app)
    assert app.quit() == 0


def test_一括リネームのダイアログを開いている間にファイルが増えても_選んだファイルだけを改名する(launch, folder):
    folder("rgb.png", "3.png")
    path = folder("rgb.png", "2.png")
    app = launch(path, ReloadWhenDisplayedImageChanged="true", CopyRenamePattern="renamed-%f")
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("B"))
    app.wait_window("Batch rename/copy of files")
    app.command("Batch rename/copy of files", 1013)  # IDC_SELECTALL
    folder("rgb.png", "1.png")
    time.sleep(1)  # 増えたファイルの通知が処理されるのを待つ
    app.command("Batch rename/copy of files", 1003)  # IDC_RENAME
    expected = ["1.png", "renamed-2.png", "renamed-3.png"]

    def names():
        return sorted(file.name for file in folder.path.iterdir())

    app.wait_until(lambda: f"ファイル名が {expected}（今は {names()}）", lambda: names() == expected)
    app.command("Batch rename/copy of files", 1005)  # IDC_CANCEL
    app.wait_closed("Batch rename/copy of files")
    app.press(VK_LEFT)
    app.wait_title("1.png")
    assert app.quit() == 0


def test_ダイアログを開いている間は表示中の画像の書き換えを反映せず_閉じた後に反映する(launch, folder):
    path = folder("rgb.png", "1.png")
    app = launch(path, ReloadWhenDisplayedImageChanged="true")
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("B"))
    app.wait_window("Batch rename/copy of files")
    shutil.copyfile(FIXTURE_DIR / "alpha.png", path)
    time.sleep(2)  # 書き換えの通知が処理されるのを待つ
    colors = app.colors(QUADRANT_CENTERS, "JPEGView-nt")
    assert matches(colors, COLORS, 20), f"ダイアログを開いている間に再読み込みした：{colors}"
    app.command("Batch rename/copy of files", 1005)  # IDC_CANCEL
    app.wait_closed("Batch rename/copy of files")
    wait_colors(app, [tuple(c * 128 // 255 for c in color) for color in COLORS], tolerance=10)
    assert app.quit() == 0


# 存在しない exe を起動する Q キー。次の画像へ移ってから、すべてを再読み込みするコマンド
MISSING_COMMAND = {
    "UserCmd0": "\"KeyCode: Q Cmd: 'jpegview-missing.exe' HelpText: 'Q\\tMissing' Flags: 'MoveToNext ReloadAll'\""
}


def test_起動できないコマンドの後も_次の画像を表示する(launch, folder):
    folder("rgb.png", "2.png")
    path = folder("rgb.png", "1.png")
    app = launch(path, **MISSING_COMMAND)
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("Q"))
    app.wait_title("2.png")
    wait_colors(app, COLORS)
    assert app.quit() == 0


@pytest.mark.parametrize("command, flags", [
    ("jpegview-missing.exe", "MoveToNext ReloadAll"),
    ("jpegview-missing.exe", "MoveToNext ReloadFileList"),
    ("cmd /c exit", "WaitForTerminate NoWindow MoveToNext ReloadFileList"),
    ("cmd /c exit", "WaitForTerminate NoWindow MoveToNext ReloadAll"),
    ("cmd /c exit", "WaitForTerminate NoWindow MoveToNext"),
])
def test_画像が_1_枚だけでも_ファイルを消さないコマンドの後に表示が残る(launch, folder, command, flags):
    path = folder("rgb.png", "1.png")
    app = launch(path, UserCmd0=f"\"KeyCode: Q Cmd: '{command}' HelpText: 'Q\\tTest' Flags: '{flags}'\"")
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("Q"))
    time.sleep(1)  # コマンドの処理を待つ
    app.press(0x71)  # F2。ファイル情報の表示を切り替えて、画面を描き直させる
    time.sleep(0.5)
    colors = app.colors(QUADRANT_CENTERS)
    assert matches(colors, COLORS, 20), f"画像が表示されていない：{colors}"
    assert app.quit() == 0


def test_画像が_1_枚だけのときに_コマンドがファイルを消すと表示も消える(launch, folder):
    path = folder("rgb.png", "1.png")
    flags = "WaitForTerminate NoWindow MoveToNext ReloadFileList"
    app = launch(path, UserCmd0=f"\"KeyCode: Q Cmd: 'cmd /c del %filename%' HelpText: 'Q\\tDelete' Flags: '{flags}'\"")
    app.wait_title(path.name)
    wait_colors(app, COLORS)
    app.press(ord("Q"))
    app.wait_until(lambda: "コマンドがファイルを消す", lambda: not path.exists())
    time.sleep(1)  # コマンドの後の処理を待つ
    app.wait_closed(path.name)
    assert app.quit() == 0
