#!/usr/bin/env python3
# vim: set ft=python ff=unix fenc=utf-8 ts=4 sw=4 sts=4 et :
# ==================================================
# 見えないデスクトップでの JPEGView の起動と操作
# 利用者の画面とキー操作を奪わないよう、専用のデスクトップを作って exe を起動する。
# 操作はウィンドウメッセージで送り、画面は PrintWindow で撮る。
#
# 引数: なし（conftest.py から読み込む）
# ==================================================

import ctypes
import os
import subprocess
import time
from ctypes import wintypes

GENERIC_ALL = 0x10000000
WM_NULL = 0x0000
WM_GETTEXT = 0x000D
WM_KEYDOWN = 0x0100
WM_KEYUP = 0x0101
WM_COMMAND = 0x0111
PW_RENDERFULLCONTENT = 2
WAIT_TIMEOUT = 0x102
CREATE_SUSPENDED = 0x4
JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE = 0x2000
JOB_OBJECT_EXTENDED_LIMIT_INFORMATION = 9

VK_ESCAPE = 0x1B
VK_SPACE = 0x20
VK_LEFT = 0x25
VK_RIGHT = 0x27
VK_DOWN = 0x28

WAIT_SECONDS = 20

user32 = ctypes.WinDLL("user32", use_last_error=True)
gdi32 = ctypes.WinDLL("gdi32", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)

WNDENUMPROC = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)


class StartupInfo(ctypes.Structure):
    _fields_ = [
        ("cb", wintypes.DWORD),
        ("lpReserved", wintypes.LPWSTR),
        ("lpDesktop", wintypes.LPWSTR),
        ("lpTitle", wintypes.LPWSTR),
        ("sizes", wintypes.DWORD * 8),
        ("wShowWindow", wintypes.WORD),
        ("cbReserved2", wintypes.WORD),
        ("lpReserved2", ctypes.c_void_p),
        ("handles", wintypes.HANDLE * 3),
    ]


class ProcessInformation(ctypes.Structure):
    _fields_ = [
        ("hProcess", wintypes.HANDLE),
        ("hThread", wintypes.HANDLE),
        ("dwProcessId", wintypes.DWORD),
        ("dwThreadId", wintypes.DWORD),
    ]


class JobLimits(ctypes.Structure):
    _fields_ = [
        ("times", ctypes.c_int64 * 2),
        ("LimitFlags", wintypes.DWORD),
        ("workingSet", ctypes.c_size_t * 2),
        ("ActiveProcessLimit", wintypes.DWORD),
        ("Affinity", ctypes.c_size_t),
        ("priority", wintypes.DWORD * 2),
        ("io", ctypes.c_uint64 * 6),
        ("memory", ctypes.c_size_t * 4),
    ]


class BitmapInfo(ctypes.Structure):
    _fields_ = [
        ("biSize", wintypes.DWORD),
        ("biWidth", wintypes.LONG),
        ("biHeight", wintypes.LONG),
        ("biPlanes", wintypes.WORD),
        ("biBitCount", wintypes.WORD),
        ("rest", wintypes.DWORD * 6),
        ("bmiColors", wintypes.DWORD * 3),
    ]


def _declare(library, name, result, *arguments):
    function = getattr(library, name)
    function.restype = result
    function.argtypes = arguments


_declare(user32, "CreateDesktopW", wintypes.HANDLE, wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_void_p,
         wintypes.DWORD, wintypes.DWORD, ctypes.c_void_p)
_declare(user32, "SetThreadDesktop", wintypes.BOOL, wintypes.HANDLE)
_declare(user32, "EnumDesktopWindows", wintypes.BOOL, wintypes.HANDLE, WNDENUMPROC, wintypes.LPARAM)
_declare(user32, "GetWindowThreadProcessId", wintypes.DWORD, wintypes.HWND, ctypes.POINTER(wintypes.DWORD))
_declare(user32, "IsWindowVisible", wintypes.BOOL, wintypes.HWND)
_declare(user32, "GetDlgItem", wintypes.HWND, wintypes.HWND, ctypes.c_int)
_declare(user32, "GetWindowTextW", ctypes.c_int, wintypes.HWND, wintypes.LPWSTR, ctypes.c_int)
_declare(user32, "GetClientRect", wintypes.BOOL, wintypes.HWND, ctypes.POINTER(wintypes.RECT))
_declare(user32, "GetWindowRect", wintypes.BOOL, wintypes.HWND, ctypes.POINTER(wintypes.RECT))
_declare(user32, "ClientToScreen", wintypes.BOOL, wintypes.HWND, ctypes.POINTER(wintypes.POINT))
_declare(user32, "PostMessageW", wintypes.BOOL, wintypes.HWND, wintypes.UINT, wintypes.WPARAM, wintypes.LPARAM)
_declare(user32, "SendMessageTimeoutW", ctypes.c_ssize_t, wintypes.HWND, wintypes.UINT, wintypes.WPARAM,
         wintypes.LPARAM, wintypes.UINT, wintypes.UINT, ctypes.c_void_p)
_declare(user32, "GetDC", wintypes.HDC, wintypes.HWND)
_declare(user32, "ReleaseDC", ctypes.c_int, wintypes.HWND, wintypes.HDC)
_declare(user32, "PrintWindow", wintypes.BOOL, wintypes.HWND, wintypes.HDC, wintypes.UINT)
_declare(gdi32, "CreateCompatibleDC", wintypes.HDC, wintypes.HDC)
_declare(gdi32, "CreateCompatibleBitmap", wintypes.HBITMAP, wintypes.HDC, ctypes.c_int, ctypes.c_int)
_declare(gdi32, "SelectObject", wintypes.HGDIOBJ, wintypes.HDC, wintypes.HGDIOBJ)
_declare(gdi32, "DeleteObject", wintypes.BOOL, wintypes.HGDIOBJ)
_declare(gdi32, "DeleteDC", wintypes.BOOL, wintypes.HDC)
_declare(gdi32, "GetDIBits", ctypes.c_int, wintypes.HDC, wintypes.HBITMAP, wintypes.UINT, wintypes.UINT,
         ctypes.c_void_p, ctypes.POINTER(BitmapInfo), wintypes.UINT)
_declare(kernel32, "CreateProcessW", wintypes.BOOL, wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p,
         ctypes.c_void_p, wintypes.BOOL, wintypes.DWORD, ctypes.c_void_p, wintypes.LPCWSTR,
         ctypes.POINTER(StartupInfo), ctypes.POINTER(ProcessInformation))
_declare(kernel32, "CreateJobObjectW", wintypes.HANDLE, ctypes.c_void_p, wintypes.LPCWSTR)
_declare(kernel32, "SetInformationJobObject", wintypes.BOOL, wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p,
         wintypes.DWORD)
_declare(kernel32, "AssignProcessToJobObject", wintypes.BOOL, wintypes.HANDLE, wintypes.HANDLE)
_declare(kernel32, "ResumeThread", wintypes.DWORD, wintypes.HANDLE)
_declare(kernel32, "WaitForSingleObject", wintypes.DWORD, wintypes.HANDLE, wintypes.DWORD)
_declare(kernel32, "GetExitCodeProcess", wintypes.BOOL, wintypes.HANDLE, ctypes.POINTER(wintypes.DWORD))
_declare(kernel32, "TerminateProcess", wintypes.BOOL, wintypes.HANDLE, wintypes.UINT)
_declare(kernel32, "CloseHandle", wintypes.BOOL, wintypes.HANDLE)


def _check(result):
    if not result:
        raise ctypes.WinError(ctypes.get_last_error())
    return result


class HiddenDesktop:
    """画面に出ないデスクトップ。作ったスレッドはこのデスクトップに移る"""

    def __init__(self):
        self.name = f"jpegview-e2e-{os.getpid()}"
        self.handle = _check(user32.CreateDesktopW(self.name, None, None, 0, GENERIC_ALL, None))
        _check(user32.SetThreadDesktop(self.handle))
        # テストが途中で落ちても JPEGView を残さないためのジョブ
        self.job = _check(kernel32.CreateJobObjectW(None, None))
        limits = JobLimits(LimitFlags=JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)
        _check(kernel32.SetInformationJobObject(
            self.job, JOB_OBJECT_EXTENDED_LIMIT_INFORMATION, ctypes.byref(limits), ctypes.sizeof(limits)))


class App:
    """見えないデスクトップで動く JPEGView 1 つ"""

    def __init__(self, desktop, exe, path, *arguments):
        self.desktop = desktop
        startup = StartupInfo(cb=ctypes.sizeof(StartupInfo), lpDesktop=desktop.name)
        process = ProcessInformation()
        command = ctypes.create_unicode_buffer(subprocess.list2cmdline([str(exe), str(path), *arguments]))
        _check(kernel32.CreateProcessW(None, command, None, None, False, CREATE_SUSPENDED, None, str(exe.parent),
                                       ctypes.byref(startup), ctypes.byref(process)))
        self.pid = process.dwProcessId
        self.process = process.hProcess
        _check(kernel32.AssignProcessToJobObject(desktop.job, self.process))
        kernel32.ResumeThread(process.hThread)
        kernel32.CloseHandle(process.hThread)

    def _windows(self):
        found = []

        def visit(hwnd, _):
            pid = wintypes.DWORD()
            user32.GetWindowThreadProcessId(hwnd, ctypes.byref(pid))
            if pid.value == self.pid and user32.IsWindowVisible(hwnd):
                title = ctypes.create_unicode_buffer(512)
                user32.GetWindowTextW(hwnd, title, len(title))
                if title.value:
                    found.append((hwnd, title.value))
            return True

        user32.EnumDesktopWindows(self.desktop.handle, WNDENUMPROC(visit), 0)
        return found

    def exit_code(self):
        """終了コード。動いている間は None"""
        if kernel32.WaitForSingleObject(self.process, 0) == WAIT_TIMEOUT:
            return None
        code = wintypes.DWORD()
        _check(kernel32.GetExitCodeProcess(self.process, ctypes.byref(code)))
        return code.value

    def wait_until(self, describe, condition):
        """condition が真を返すまで待ち、その値を返す"""
        deadline = time.monotonic() + WAIT_SECONDS
        while True:
            assert self.exit_code() is None, f"JPEGView が終了した（コード {self.exit_code():#x}）：{describe()}"
            value = condition()
            if value:
                return value
            assert time.monotonic() < deadline, f"{WAIT_SECONDS} 秒待っても次の状態にならない：{describe()}"
            time.sleep(0.02)

    def title(self):
        windows = self._windows()
        return windows[0][1] if windows else ""

    def wait_title(self, name):
        """タイトルに name が出るまで待つ"""
        self.wait_until(lambda: f"タイトルに {name}（今は {self.title()!r}）", lambda: name in self.title())

    def wait_window(self, title):
        """タイトルに title を含むウィンドウが出るまで待ち、そのハンドルを返す"""
        return self.wait_until(
            lambda: f"{title} を含むウィンドウの表示",
            lambda: next((hwnd for hwnd, text in self._windows() if title in text), None))

    def wait_closed(self, title):
        """タイトルに title を含むウィンドウがなくなるまで待つ"""
        self.wait_until(
            lambda: f"{title} を含むウィンドウがなくなる",
            lambda: all(title not in text for _, text in self._windows()))

    def command(self, title, command_id):
        """タイトルに title を含むウィンドウへ WM_COMMAND を送る"""
        _check(user32.PostMessageW(self.wait_window(title), WM_COMMAND, command_id, 0))

    def control_text(self, title, control_id):
        """タイトルに title を含むダイアログにある、部品の文字列"""
        control = _check(user32.GetDlgItem(self.wait_window(title), control_id))
        text = ctypes.create_unicode_buffer(512)
        _check(user32.SendMessageTimeoutW(control, WM_GETTEXT, len(text), ctypes.addressof(text), 0,
                                          WAIT_SECONDS * 1000, None))
        return text.value

    def press(self, key):
        """処理中の操作が終わってから、キーを 1 回押す。JPEGView は画像の切り替え中に届いたキーを捨てる"""
        hwnd = self.wait_until(lambda: "ウィンドウの表示", self._windows)[0][0]
        _check(user32.SendMessageTimeoutW(hwnd, WM_NULL, 0, 0, 0, WAIT_SECONDS * 1000, None))
        _check(user32.PostMessageW(hwnd, WM_KEYDOWN, key, 0))
        _check(user32.PostMessageW(hwnd, WM_KEYUP, key, 0xC0000000))

    def colors(self, offsets, title=""):
        """タイトルに title を含む最初のウィンドウで、クライアント領域の中央から offsets だけ離れた画素の色 (R, G, B) の一覧"""
        hwnd = self.wait_window(title)
        window, client, origin = wintypes.RECT(), wintypes.RECT(), wintypes.POINT()
        user32.GetWindowRect(hwnd, ctypes.byref(window))
        user32.GetClientRect(hwnd, ctypes.byref(client))
        user32.ClientToScreen(hwnd, ctypes.byref(origin))
        width, height = window.right - window.left, window.bottom - window.top
        screen = user32.GetDC(None)
        memory = gdi32.CreateCompatibleDC(screen)
        bitmap = gdi32.CreateCompatibleBitmap(screen, width, height)
        previous = gdi32.SelectObject(memory, bitmap)
        user32.PrintWindow(hwnd, memory, PW_RENDERFULLCONTENT)
        gdi32.SelectObject(memory, previous)
        info = BitmapInfo(biSize=40, biWidth=width, biHeight=-height, biPlanes=1, biBitCount=32)
        pixels = ctypes.create_string_buffer(width * height * 4)
        gdi32.GetDIBits(memory, bitmap, 0, height, pixels, ctypes.byref(info), 0)
        gdi32.DeleteObject(bitmap)
        gdi32.DeleteDC(memory)
        user32.ReleaseDC(None, screen)
        center_x = origin.x - window.left + client.right // 2
        center_y = origin.y - window.top + client.bottom // 2
        result = []
        for x, y in offsets:
            position = ((center_y + y) * width + center_x + x) * 4
            result.append(tuple(reversed(pixels.raw[position:position + 3])))
        return result

    def quit(self):
        """Escape で終了し、終了コードを返す"""
        self.press(VK_ESCAPE)
        return self.wait_exit()

    def wait_exit(self):
        """終了を待ち、終了コードを返す"""
        result = kernel32.WaitForSingleObject(self.process, WAIT_SECONDS * 1000)
        assert result != WAIT_TIMEOUT, f"{WAIT_SECONDS} 秒待っても JPEGView が終了しない"
        return self.exit_code()

    def kill(self):
        """動いていれば強制終了する"""
        if self.exit_code() is None:
            kernel32.TerminateProcess(self.process, 1)
            kernel32.WaitForSingleObject(self.process, WAIT_SECONDS * 1000)
        kernel32.CloseHandle(self.process)
