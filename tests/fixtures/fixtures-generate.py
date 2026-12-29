#!/usr/bin/env python3
# vim: set ft=python ff=unix fenc=utf-8 ts=4 sw=4 sts=4 et :
# /// script
# requires-python = ">=3.12,<3.14"
# dependencies = ["pillow==12.0.0", "pillow-heif==1.1.1"]
# ///
#
# ==================================================
# テスト用画像の生成
# 単体テストと E2E テストが読む画像を、このスクリプトと同じディレクトリに作る。
# 画像は 160x120（alpha-large.png だけは 800x600）を 4 分割し、左上から赤、緑、青、黄で塗る。
# アニメーションのフレーム n は、4 色を n 個ずらして塗る。
# 生成物はコミットするので、テストの実行時にこのスクリプトは使わない。
#
# 依存ツール:
#   - ImageMagick（JPEG XL、PSD、QOI、TGA の書き出し）
#   - PowerShell（JPEG XR の書き出し）
# ==================================================

import gzip
import struct
import subprocess
import tempfile
from pathlib import Path

import pillow_heif
from PIL import Image, ImageCms
from PIL.TiffImagePlugin import IFDRational

OUT_DIR = Path(__file__).resolve().parent
WIDTH = 160
HEIGHT = 120
COLORS = [(200, 30, 30), (30, 160, 60), (30, 60, 200), (230, 210, 40)]
ORIENTATION_TAG = 0x0112

SVG = """<svg xmlns="http://www.w3.org/2000/svg" width="160" height="120" viewBox="0 0 160 120">
<rect x="0" y="0" width="80" height="60" fill="rgb(200,30,30)"/>
<rect x="80" y="0" width="80" height="60" fill="rgb(30,160,60)"/>
<rect x="0" y="60" width="80" height="60" fill="rgb(30,60,200)"/>
<rect x="80" y="60" width="80" height="60" fill="rgb(230,210,40)"/>
</svg>
"""


def quadrants(shift=0, size=(WIDTH, HEIGHT), mode="RGB"):
    width, height = size
    image = Image.new("RGB", size)
    for i in range(4):
        x = (i % 2) * (width // 2)
        y = (i // 2) * (height // 2)
        image.paste(COLORS[(i + shift) % 4], (x, y, x + width // 2, y + height // 2))
    return image.quantize(4, dither=Image.Dither.NONE) if mode == "P" else image.convert(mode)


def magick(*args):
    subprocess.run(["magick", *map(str, args)], check=True)


# 線形の RGGB ベイヤー配列を持つ、非圧縮の DNG。
# icc を渡すと、区画ごとの明るさを 1 値で持つモノクロの DNG にし、ICC プロファイルを埋め込む
def write_dng(path, icc=None):
    image = quadrants(mode="RGB" if icc is None else "L")
    raw = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            if icc is None:
                r, g, b = image.getpixel((x, y))
                value = (r if x % 2 == 0 else g) if y % 2 == 0 else (g if x % 2 == 0 else b)
            else:
                value = image.getpixel((x, y))
            raw += struct.pack("<H", round((value / 255) ** 2.2 * 65535))

    def rationals(values):
        return b"".join(struct.pack("<ii", round(v * 10000), 10000) for v in values)

    entries = [
        (254, 4, 1, struct.pack("<I", 0)),
        (256, 4, 1, struct.pack("<I", WIDTH)),
        (257, 4, 1, struct.pack("<I", HEIGHT)),
        (258, 3, 1, struct.pack("<H", 16)),
        (259, 3, 1, struct.pack("<H", 1)),
        (262, 3, 1, struct.pack("<H", 32803)),
        (271, 2, 5, b"Test\0"),
        (272, 2, 5, b"Test\0"),
        (273, 4, 1, None),
        (274, 3, 1, struct.pack("<H", 1)),
        (277, 3, 1, struct.pack("<H", 1)),
        (278, 4, 1, struct.pack("<I", HEIGHT)),
        (279, 4, 1, struct.pack("<I", len(raw))),
        (284, 3, 1, struct.pack("<H", 1)),
        (33421, 3, 2, struct.pack("<HH", 2, 2)),
        (33422, 1, 4, bytes([0, 1, 1, 2])),
        (50706, 1, 4, bytes([1, 4, 0, 0])),
        (50708, 2, 5, b"Test\0"),
        (50717, 4, 1, struct.pack("<I", 65535)),
        (50721, 10, 9, rationals([3.2406, -1.5372, -0.4986, -0.9689, 1.8758, 0.0415, 0.0557, -0.2040, 1.0570])),
        (50728, 5, 3, rationals([1.0, 1.0, 1.0])),
        (50778, 3, 1, struct.pack("<H", 21)),
    ]
    if icc is not None:
        # ベイヤー配列、色行列、ホワイトバランスのタグを持たない LinearRaw にする
        entries = [e for e in entries if e[0] not in (33421, 33422, 50721, 50728)]
        entries = [(262, 3, 1, struct.pack("<H", 34892)) if e[0] == 262 else e for e in entries]
        entries.append((34675, 7, len(icc), icc))
        entries.sort(key=lambda e: e[0])
    extra_offset = 8 + 2 + 12 * len(entries) + 4
    extra = b""
    extra_positions = {}
    for tag, _, _, data in entries:
        if data is not None and len(data) > 4:
            extra_positions[tag] = extra_offset + len(extra)
            extra += data + b"\0" * (len(data) % 2)
    strip_offset = extra_offset + len(extra)
    ifd = struct.pack("<H", len(entries))
    for tag, kind, count, data in entries:
        if data is None:
            data = struct.pack("<I", strip_offset)
        elif tag in extra_positions:
            data = struct.pack("<I", extra_positions[tag])
        ifd += struct.pack("<HHI", tag, kind, count) + data.ljust(4, b"\0")
    path.write_bytes(b"II*\0" + struct.pack("<I", 8) + ifd + struct.pack("<I", 0) + extra + raw)


frames = [quadrants(n) for n in range(3)]

quadrants().save(OUT_DIR / "baseline.jpg", quality=95, subsampling=0)
quadrants().save(OUT_DIR / "progressive.jpg", quality=95, subsampling=2, progressive=True)
quadrants(mode="CMYK").save(OUT_DIR / "cmyk.jpg", quality=95)
exif = Image.Exif()
exif[ORIENTATION_TAG] = 6
quadrants().rotate(90, expand=True).save(OUT_DIR / "exif-rotated.jpg", quality=95, subsampling=0, exif=exif)

quadrants().save(OUT_DIR / "rgb.png")
quadrants(mode="P").save(OUT_DIR / "palette.png")
translucent = quadrants(mode="RGBA")
translucent.putalpha(128)
translucent.save(OUT_DIR / "alpha.png")
large_translucent = quadrants(size=(800, 600), mode="RGBA")
large_translucent.putalpha(128)
large_translucent.save(OUT_DIR / "alpha-large.png")
frames[0].save(OUT_DIR / "animated.png", save_all=True, append_images=frames[1:], duration=100, loop=0)
# 静止画用の 1 枚目を持ち、それをアニメーションに含めない APNG
quadrants(3).save(OUT_DIR / "animated-default-image.png", save_all=True, append_images=frames, default_image=True, duration=100, loop=0)

quadrants(mode="P").save(OUT_DIR / "static.gif")
frames[0].save(OUT_DIR / "animated.gif", save_all=True, append_images=frames[1:], duration=100, loop=0)

quadrants().save(OUT_DIR / "rgb24.bmp")
quadrants(mode="P").save(OUT_DIR / "palette8.bmp")
quadrants().save(OUT_DIR / "lzw.tif", compression="tiff_lzw")

quadrants().save(OUT_DIR / "lossy.webp", quality=95)
quadrants().save(OUT_DIR / "lossless.webp", lossless=True)
frames[0].save(OUT_DIR / "animated.webp", save_all=True, append_images=frames[1:], duration=100, loop=0, lossless=True)

quadrants().save(OUT_DIR / "still.avif", quality=95, subsampling="4:4:4")
frames[0].save(OUT_DIR / "animated.avif", save_all=True, append_images=frames[1:], duration=100, quality=95)
pillow_heif.register_heif_opener()
quadrants().save(OUT_DIR / "still.heic", quality=95)
exif = Image.Exif()
exif[0x0110] = "Test Camera"
exif[0x8769] = {0x829A: IFDRational(1, 250)}
quadrants().save(OUT_DIR / "exif.heic", quality=95, exif=exif.tobytes())

(OUT_DIR / "plain.svg").write_text(SVG, encoding="utf-8", newline="\n")
(OUT_DIR / "plain.svgz").write_bytes(gzip.compress(SVG.encode("utf-8"), mtime=0))
write_dng(OUT_DIR / "bayer.dng")
write_dng(OUT_DIR / "mono-icc.dng", ImageCms.ImageCmsProfile(ImageCms.createProfile("sRGB")).tobytes())

with tempfile.TemporaryDirectory() as temp:
    paths = []
    for n, frame in enumerate(frames):
        paths.append(Path(temp) / f"{n}.png")
        frame.save(paths[-1])
    magick(paths[0], "-quality", "100", OUT_DIR / "still.jxl")
    magick("-delay", "10", *paths, "-quality", "100", OUT_DIR / "animated.jxl")
    magick(paths[0], "-alpha", "off", "-compress", "none", OUT_DIR / "raw.tga")
    magick(paths[0], "-alpha", "off", "-compress", "rle", OUT_DIR / "rle.tga")
    magick(paths[0], "-alpha", "off", "-compress", "rle", OUT_DIR / "rle.psd")
    magick(paths[0], "-alpha", "off", OUT_DIR / "rgb.qoi")
    script = (
        "$ErrorActionPreference = 'Stop';"
        "Add-Type -AssemblyName PresentationCore;"
        "$e = New-Object System.Windows.Media.Imaging.WmpBitmapEncoder;"
        "$e.Lossless = $true;"
        f"$e.Frames.Add([System.Windows.Media.Imaging.BitmapFrame]::Create([Uri]'{paths[0]}'));"
        f"$s = [IO.File]::Create('{OUT_DIR / 'lossless.jxr'}'); $e.Save($s); $s.Close()"
    )
    subprocess.run(["powershell", "-NoProfile", "-Command", script], check=True)
