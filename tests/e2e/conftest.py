#!/usr/bin/env python3
# vim: set ft=python ff=unix fenc=utf-8 ts=4 sw=4 sts=4 et :
# ==================================================
# E2E テストの共通処理
# ビルド済みの JPEGView を一時ディレクトリへ写し、写しの横にテスト用の設定ファイルを置く。
# 利用者の設定ファイルとパラメータ DB は読み書きしない。
#
# 引数:
#   --app-dir: JPEGView.exe のあるディレクトリ（既定は Release|x64 のビルド出力）
# ==================================================

import itertools
import shutil
from pathlib import Path

import pytest

from desktop import App, HiddenDesktop

ROOT = Path(__file__).resolve().parents[2]
SETTINGS = Path(__file__).with_name("JPEGView.ini")
DEFAULT_APP_DIR = ROOT / "src" / "JPEGView" / "bin" / "x64" / "Release"
FIXTURE_DIR = ROOT / "tests" / "fixtures"


def pytest_addoption(parser):
    parser.addoption("--app-dir", type=Path, default=DEFAULT_APP_DIR)


def pytest_configure(config):
    exe = config.getoption("--app-dir") / "JPEGView.exe"
    if not exe.is_file():
        pytest.exit(f"{exe} がない。先に JPEGView をビルドする（task build、または --app-dir で場所を指定する）", returncode=2)


@pytest.fixture(scope="session")
def desktop():
    return HiddenDesktop()


@pytest.fixture(scope="session")
def exe(request, tmp_path_factory):
    target = tmp_path_factory.mktemp("app") / "JPEGView"
    ignored = shutil.ignore_patterns("*.pdb", "ParamDB.db", "JPEGView.ini*", "KeyMap.txt")
    shutil.copytree(request.config.getoption("--app-dir"), target, ignore=ignored)
    shutil.copy(SETTINGS, target)
    # 既定のキーで呼べないコマンドを、空いているキーに割り当てる
    keys = (target / "KeyMap.txt.default").read_bytes()
    (target / "KeyMap.txt").write_bytes(keys + b"\r\nE IDM_CHANGESIZE\r\nB IDM_BATCH_COPY\r\nV IDM_ABOUT\r\n")
    return target / "JPEGView.exe"


_settings_numbers = itertools.count(1)


def write_settings(app_dir, settings):
    """テスト用の設定の値を settings で置き換えた INI を書き、そのファイル名を返す"""
    lines = SETTINGS.read_text(encoding="utf-8").splitlines()
    lines = [line for line in lines if line.partition("=")[0] not in settings]
    lines += [f"{key}={value}" for key, value in settings.items()]
    name = f"settings-{next(_settings_numbers)}.ini"
    (app_dir / name).write_text("\n".join(lines) + "\n", encoding="utf-8")
    return name


@pytest.fixture
def launch(desktop, exe):
    apps = []

    def start(path, *arguments, **settings):
        if settings:
            arguments = [*arguments, "/ini", write_settings(exe.parent, settings)]
        apps.append(App(desktop, exe, path, *arguments))
        return apps[-1]

    yield start
    for app in apps:
        app.kill()


@pytest.fixture
def folder(tmp_path):
    """名前を付けてテスト用画像を写せる空のフォルダー"""

    def add(fixture, name=None):
        return Path(shutil.copy(FIXTURE_DIR / fixture, tmp_path / (name or fixture)))

    add.path = tmp_path
    return add
