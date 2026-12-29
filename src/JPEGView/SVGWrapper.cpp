#include "stdafx.h"
#include "SVGWrapper.h"
#include "MaxImageDef.h"

#ifndef WINXP

#include <shlobj.h>
#include <lunasvg.h>
#include <zlib.h>
#include <string_view>

// SVGZ (gzip 圧縮 SVG) を展開
// 展開後のサイズは非圧縮 SVG と同じ MAX_SVG_FILE_SIZE を上限とし、超えた場合と gzip が不正な場合は NULL を返す
unsigned char* SvgReader::DecompressSvgz(const void* data, int size, unsigned long& outSize) {
	if (size < 2) return NULL;

	// gzip マジックバイト判定 (0x1F 0x8B)
	const unsigned char* bytes = (const unsigned char*)data;
	if (bytes[0] != 0x1F || bytes[1] != 0x8B) {
		// 通常の SVG（非圧縮）
		return NULL;
	}

	// 展開先バッファ確保（入力の 20 倍を初期サイズと仮定し、上限で頭打ちにする）
	unsigned long bufferSize = min((unsigned long)size * 20, (unsigned long)MAX_SVG_FILE_SIZE);
	unsigned char* buffer = new unsigned char[bufferSize];

	z_stream stream = {};
	stream.next_in = (Bytef*)data;
	stream.avail_in = size;
	stream.next_out = buffer;
	stream.avail_out = bufferSize;

	// inflateInit2 で gzip 形式を指定 (windowBits = 15 + 16)
	int ret = inflateInit2(&stream, 15 + 16);
	if (ret != Z_OK) {
		delete[] buffer;
		return NULL;
	}

	// 展開実行（必要に応じてバッファを拡張）
	while (true) {
		ret = inflate(&stream, Z_NO_FLUSH);
		if (ret == Z_STREAM_END) {
			// 展開完了
			outSize = stream.total_out;
			inflateEnd(&stream);
			return buffer;
		}
		if (ret != Z_OK && ret != Z_BUF_ERROR) {
			// エラー
			inflateEnd(&stream);
			delete[] buffer;
			return NULL;
		}

		// 出力に空きを残して止まったときは、入力が途中で切れている
		if (stream.avail_out != 0) {
			inflateEnd(&stream);
			delete[] buffer;
			return NULL;
		}

		// バッファ不足の場合は上限まで拡張し、上限を超える SVGZ は拒否する
		if (bufferSize >= MAX_SVG_FILE_SIZE) {
			inflateEnd(&stream);
			delete[] buffer;
			return NULL;
		}
		unsigned long newSize = min(bufferSize * 2, (unsigned long)MAX_SVG_FILE_SIZE);
		unsigned char* newBuffer = new unsigned char[newSize];
		memcpy(newBuffer, buffer, bufferSize);
		delete[] buffer;
		buffer = newBuffer;
		stream.next_out = buffer + bufferSize;
		stream.avail_out = newSize - bufferSize;
		bufferSize = newSize;
	}
}

// <image> 要素を描画対象から外す
// lunasvg は <image> の href を data: 以外ならそのままファイルとして開き（UNC パスなら SMB 接続で NTLM 認証情報を送出する）、
// data: なら同梱 stb_image でデコードする（GIF などに既知の脆弱性がある）。
// タグ名を同じ長さの未知の要素名 "<_mage" へ置き換え、lunasvg に読み込ませない。
void SvgReader::DisableImageElements(char* data, size_t size) {
	static const char tag[] = "<image";
	const size_t tagLen = sizeof(tag) - 1;
	for (size_t i = 0; i + tagLen < size; i++) {
		if (memcmp(data + i, tag, tagLen) != 0) {
			continue;
		}
		// 要素名の直後は空白、'/'、'>' のいずれか（<imageFoo などの別名は対象外）
		char next = data[i + tagLen];
		if (next == ' ' || next == '\t' || next == '\r' || next == '\n' || next == '/' || next == '>') {
			data[i + 1] = '_';
		}
	}
}

// 画面サイズに基づく最適レンダリングサイズを計算
void SvgReader::CalculateFitSize(float svgWidth, float svgHeight,
	int& outWidth, int& outHeight) {
	// プライマリモニタの画面解像度を取得
	int screenWidth = ::GetSystemMetrics(SM_CXSCREEN);
	int screenHeight = ::GetSystemMetrics(SM_CYSCREEN);

	// アスペクト比を維持して画面に収まるサイズを計算
	float scaleX = (float)screenWidth / svgWidth;
	float scaleY = (float)screenHeight / svgHeight;
	float scale = min(scaleX, scaleY);

	outWidth = (int)(svgWidth * scale);
	outHeight = (int)(svgHeight * scale);

	// 次元上限チェック
	if (outWidth > MAX_IMAGE_DIMENSION) {
		float ratio = (float)MAX_IMAGE_DIMENSION / outWidth;
		outWidth = MAX_IMAGE_DIMENSION;
		outHeight = (int)(outHeight * ratio);
	}
	if (outHeight > MAX_IMAGE_DIMENSION) {
		float ratio = (float)MAX_IMAGE_DIMENSION / outHeight;
		outHeight = MAX_IMAGE_DIMENSION;
		outWidth = (int)(outWidth * ratio);
	}
	outWidth = max(1, outWidth);
	outHeight = max(1, outHeight);
}

// フォールバック用日本語フォントの登録
static bool RegisterFallbackFonts() {
	// システムフォントディレクトリの動的取得
	char fontsDir[MAX_PATH] = {};
	if (FAILED(::SHGetFolderPathA(NULL, CSIDL_FONTS, NULL, 0, fontsDir))) {
		// フォールバック: 標準パスを使用
		strcpy_s(fontsDir, "C:\\Windows\\Fonts");
	}

	// Yu Gothic → Meiryo → MS Gothic の優先順
	// Yu Gothic, MS Gothic は Win11 コアフォント（全エディション同梱）
	// Meiryo は Supplemental だが日本語環境では通常インストール済み
	static const char* fontFiles[] = {
		"YuGothR.ttc",
		"meiryo.ttc",
		"msgothic.ttc",
	};
	for (const char* fontFile : fontFiles) {
		char fontPath[MAX_PATH];
		sprintf_s(fontPath, "%s\\%s", fontsDir, fontFile);
		if (::GetFileAttributesA(fontPath) != INVALID_FILE_ATTRIBUTES) {
			// generic family 名で登録し、Arial 等へのフォールバックを防ぐ
			lunasvg_add_font_face_from_file("sans-serif", false, false, fontPath);
			lunasvg_add_font_face_from_file("serif", false, false, fontPath);
			lunasvg_add_font_face_from_file("monospace", false, false, fontPath);
			// font-family 未指定時のフォールバック
			lunasvg_add_font_face_from_file("", false, false, fontPath);
			break;
		}
	}
	return true;
}

// 要素の入れ子が MAX_SVG_ELEMENT_DEPTH を超えるかの判定
static bool ExceedsElementDepth(std::string_view svg) {
	int depth = 0;
	size_t pos = 0;
	while ((pos = svg.find('<', pos)) != std::string_view::npos) {
		std::string_view rest = svg.substr(pos);
		std::string_view terminator;
		size_t startLength = 0;
		if (rest.substr(0, 2) == "<?") {
			terminator = "?>";
			startLength = 2;
		} else if (rest.substr(0, 4) == "<!--") {
			terminator = "-->";
			startLength = 4;
		} else if (rest.substr(0, 9) == "<![CDATA[") {
			terminator = "]]>";
			startLength = 9;
		}
		if (!terminator.empty()) {
			pos = svg.find(terminator, pos + startLength);
			if (pos == std::string_view::npos) {
				return false;
			}
			pos += terminator.size();
			continue;
		}

		bool isDeclaration = rest.substr(0, 2) == "<!";
		bool isEndTag = rest.substr(0, 2) == "</";
		int brackets = 0;
		char quote = 0;
		size_t end = pos + 1;
		for (; end < svg.size(); end++) {
			char c = svg[end];
			if (isDeclaration) {
				if (c == '[') {
					brackets++;
				} else if (c == ']' && brackets > 0) {
					brackets--;
				} else if (c == '>' && brackets == 0) {
					break;
				}
			} else if (quote != 0) {
				if (c == quote) {
					quote = 0;
				}
			} else if (c == '"' || c == '\'') {
				quote = c;
			} else if (c == '>') {
				break;
			}
		}
		if (end == svg.size()) {
			return false;
		}
		if (isEndTag) {
			depth--;
		} else if (!isDeclaration && svg[end - 1] != '/' && ++depth > MAX_SVG_ELEMENT_DEPTH) {
			return true;
		}
		pos = end + 1;
	}
	return false;
}

void* SvgReader::ReadImage(int& width, int& height, int& bpp,
	bool& outOfMemory, void* buffer, int sizebytes)
{
	static const bool fontsInitialized = RegisterFallbackFonts();

	outOfMemory = false;
	width = height = 0;
	bpp = 4;  // BGRA

	if (buffer == NULL || sizebytes <= 0 || sizebytes > MAX_SVG_FILE_SIZE) {
		return NULL;
	}

	char* svgData = (char*)buffer;
	int svgSize = sizebytes;
	unsigned char* decompressedData = NULL;

	// SVGZ 判定と展開
	unsigned long decompressedSize = 0;
	decompressedData = DecompressSvgz(buffer, sizebytes, decompressedSize);
	if (decompressedData != NULL) {
		svgData = (char*)decompressedData;
		svgSize = decompressedSize;
	}

	DisableImageElements(svgData, svgSize);

	if (ExceedsElementDepth(std::string_view(svgData, svgSize))) {
		delete[] decompressedData;
		return NULL;
	}

	// SVG パース
	auto document = lunasvg::Document::loadFromData(svgData, svgSize);
	if (decompressedData != NULL) {
		delete[] decompressedData;
	}

	if (document == nullptr) {
		return NULL;
	}

	// SVG サイズ取得
	float svgWidth = (float)document->width();
	float svgHeight = (float)document->height();

	// サイズが未定義の場合はバウンディングボックスから取得
	if (svgWidth <= 0 || svgHeight <= 0) {
		auto box = document->boundingBox();
		svgWidth = box.w;
		svgHeight = box.h;
	}

	if (svgWidth <= 0 || svgHeight <= 0) {
		return NULL;
	}

	// 画面フィットサイズ計算
	CalculateFitSize(svgWidth, svgHeight, width, height);

	// ピクセル上限チェック
	if (abs((double)width * height) > MAX_IMAGE_PIXELS) {
		outOfMemory = true;
		return NULL;
	}

	// ビットマップレンダリング（白背景: 0xFFFFFFFF）
	auto bitmap = document->renderToBitmap(width, height, 0xFFFFFFFF);
	if (bitmap.isNull()) {
		outOfMemory = true;
		return NULL;
	}

	// ピクセルデータ取得（lunasvg は ARGB 形式で返す）
	const uint32_t* argbData = (const uint32_t*)bitmap.data();
	int pixelCount = width * height;

	// BGRA 形式にコピー
	unsigned char* pPixelData = new unsigned char[pixelCount * 4];
	for (int i = 0; i < pixelCount; i++) {
		uint32_t pixel = argbData[i];
		// ARGB → BGRA (白背景なので alpha は無視してよい)
		pPixelData[i * 4 + 0] = (pixel >> 0) & 0xFF;  // B
		pPixelData[i * 4 + 1] = (pixel >> 8) & 0xFF;  // G
		pPixelData[i * 4 + 2] = (pixel >> 16) & 0xFF; // R
		pPixelData[i * 4 + 3] = (pixel >> 24) & 0xFF; // A
	}

	return pPixelData;
}

#endif  // !WINXP
