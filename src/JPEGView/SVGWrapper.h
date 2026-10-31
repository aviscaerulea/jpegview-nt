#pragma once

// lunasvg ベースの SVG/SVGZ レンダリングラッパー
class SvgReader
{
public:
	// SVG/SVGZ を BGRA ピクセルデータとしてレンダリング
	// 非圧縮 SVG は <image> 要素の無効化のため buffer を直接書き換える
	// 戻り値: BGRA ピクセルデータ (new unsigned char[])、失敗時 NULL
	static void* ReadImage(int& width, int& height, int& bpp,
		bool& outOfMemory, void* buffer, int sizebytes);

private:
	// 画面サイズに基づく最適レンダリングサイズを計算
	static void CalculateFitSize(float svgWidth, float svgHeight,
		int& outWidth, int& outHeight);

	// SVGZ (gzip 圧縮 SVG) を展開
	// 展開後のサイズが MAX_SVG_FILE_SIZE を超える場合と gzip が不正な場合は NULL を返す
	static unsigned char* DecompressSvgz(const void* data,
		int size, unsigned long& outSize);

	// <image> 要素を描画対象から外す
	// 外部ファイル参照（UNC パスによる NTLM 認証情報の送出）と、埋め込み画像のデコードを防ぐ
	static void DisableImageElements(char* data, size_t size);
};
