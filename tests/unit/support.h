#pragma once

#include "doctest.h"
#include "stdafx.h"
#include "ImageLoadThread.h"
#include "JPEGImage.h"
#include <memory>
#include <string>
#include <vector>

typedef std::vector<unsigned char> Bytes;

// 4 分割した画像の、区画ごとの色（赤、緑、青の順）
extern const int QUADRANT_COLORS[4][3];

// UTF-8 への変換
std::string ToUtf8(LPCTSTR text);

// tests/fixtures にある画像の絶対パス
CString FixturePath(LPCTSTR name);

// ファイル全体の読み込み
Bytes ReadBytes(LPCTSTR path);

// テストの終了時に消える一時ディレクトリ
class TempDir {
public:
	TempDir();
	~TempDir();
	// ディレクトリ内のファイルの絶対パス
	CString Path(LPCTSTR name) const;
	// ファイルの書き出し。書いたファイルの絶対パスを返す
	CString Write(LPCTSTR name, const Bytes& data) const;
private:
	CString m_path;
};

// レイヤーを持たないグレースケール 8 ビットの PSD。version は 1 が PSD、2 が PSB
Bytes GrayPsd(int version, unsigned int channels, unsigned int height, unsigned int width, unsigned int compression, const Bytes& data);

// 読み込みの結果
struct LoadResult {
	std::unique_ptr<CJPEGImage> Image;
	bool OutOfMemory;
	bool Exception;
};

// 製品と同じ読み込みスレッドで画像を読む
// 時間内に終わらない読み込みは固まったとみなし、ファイル名を表示してテストのプロセスを終了する
class Loader {
public:
	LoadResult Load(LPCTSTR path, int frame = 0);
	void Release(LPCTSTR path) { m_thread.ReleaseFile(path); }
private:
	CImageLoadThread m_thread;
};

// 読み込んだ画像が、4 分割の色をずらした数 shift、明るさの倍率 scale のとおりに塗られているかの検査
void CheckQuadrants(CJPEGImage& image, int shift = 0, double scale = 1.0, int tolerance = 12);
