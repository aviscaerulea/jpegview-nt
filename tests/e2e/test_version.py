#!/usr/bin/env python3
# vim: set ft=python ff=unix fenc=utf-8 ts=4 sw=4 sts=4 et :
# ==================================================
# 版の表示の E2E テスト
# 期待値は、ビルド元のソースを Git のタグで表した版とする。
#
# 引数: なし（pytest から実行する）
# ==================================================

import re
import subprocess

from conftest import ROOT

IDC_JPEGVIEW = 1002


def output(*command):
    """コマンドの標準出力を空白で区切った一覧"""
    return subprocess.run(command, cwd=ROOT, check=True, capture_output=True, text=True).stdout.split()


def source_version():
    """ビルド元のソースを Git のタグで表した版"""
    return output("git", "describe", "--tags", "--always", "--dirty", "--match", "v*-*")[0].removeprefix("v")


def test_バージョン情報の画面は_ビルド元のタグの版を表示する(launch, folder):
    app = launch(folder("rgb.png"))
    app.wait_title("rgb.png")
    app.press(ord("V"))
    assert app.control_text("About JPEGView-nt", IDC_JPEGVIEW) == f"JPEGView-nt {source_version()}"


def test_ファイルのプロパティは_ビルド元のタグの版を示す(exe):
    version = source_version()
    numbers = re.match(r"\d+(\.\d+){3}", version)
    fields = "$v.FileVersion; $v.ProductVersion; [string]$v.FileVersionRaw; [string]$v.ProductVersionRaw"
    shown = output("powershell", "-NoProfile", "-Command", f"$v = (Get-Item -LiteralPath '{exe}').VersionInfo; {fields}")
    assert shown == [version] * 2 + [numbers[0] if numbers else "0.0.0.0"] * 2
