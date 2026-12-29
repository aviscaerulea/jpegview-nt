#include "support.h"
#include "EXIFReader.h"
#include <algorithm>

struct StillCase {
	LPCTSTR Name;
	EImageFormat Format;
	int Tolerance;
};

static const StillCase STILL_CASES[] = {
	{ _T("baseline.jpg"), IF_JPEG, 12 },
	{ _T("progressive.jpg"), IF_JPEG, 12 },
	{ _T("rgb.png"), IF_PNG, 0 },
	{ _T("palette.png"), IF_PNG, 0 },
	{ _T("static.gif"), IF_GIF, 0 },
	{ _T("rgb24.bmp"), IF_WindowsBMP, 0 },
	{ _T("palette8.bmp"), IF_WindowsBMP, 0 },
	{ _T("lzw.tif"), IF_TIFF, 0 },
	{ _T("raw.tga"), IF_TGA, 0 },
	{ _T("rle.tga"), IF_TGA, 0 },
	{ _T("rle.psd"), IF_PSD, 0 },
	{ _T("rgb.qoi"), IF_QOI, 0 },
	{ _T("lossy.webp"), IF_WEBP, 12 },
	{ _T("lossless.webp"), IF_WEBP, 0 },
	{ _T("still.jxl"), IF_JXL, 2 },
	{ _T("still.avif"), IF_AVIF, 12 },
	{ _T("still.heic"), IF_HEIF, 12 },
	{ _T("lossless.jxr"), IF_WIC, 0 },
	{ _T("bayer.dng"), IF_CameraRAW, 40 },
};

TEST_CASE("対応形式の静止画を、元の色と寸法で読む") {
	Loader loader;
	for (const StillCase& c : STILL_CASES) {
		CAPTURE(ToUtf8(c.Name));
		LoadResult result = loader.Load(FixturePath(c.Name));
		CHECK_UNARY(result.Image != nullptr);
		if (result.Image) {
			CHECK(result.Image->GetImageFormat() == c.Format);
			CHECK(result.Image->OrigWidth() == 160);
			CHECK(result.Image->OrigHeight() == 120);
			CHECK_FALSE(result.Image->IsAnimation());
			CheckQuadrants(*result.Image, 0, 1.0, c.Tolerance);
		}
	}
}

TEST_CASE("RLE 圧縮した 16 ビットの TGA を、非圧縮と同じ色で読む") {
	const Bytes header = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 0, 1, 0, 16, 0x20 };
	Bytes raw = header, rle = header;
	rle[2] = 10;
	// 赤、赤、緑
	raw.insert(raw.end(), { 0x00, 0x7c, 0x00, 0x7c, 0xe0, 0x03 });
	rle.insert(rle.end(), { 0x81, 0x00, 0x7c, 0x00, 0xe0, 0x03 });
	TempDir temp;
	Loader loader;
	LoadResult expected = loader.Load(temp.Write(_T("raw.tga"), raw));
	LoadResult actual = loader.Load(temp.Write(_T("rle.tga"), rle));
	REQUIRE(expected.Image);
	REQUIRE(actual.Image);
	const unsigned char* pixels = (const unsigned char*)expected.Image->OriginalPixels();
	CHECK(pixels[2] == 0xf8);
	CHECK(pixels[7] == 0xf8);
	CHECK(memcmp(actual.Image->OriginalPixels(), pixels, 9) == 0);
}

TEST_CASE("CMYK の JPEG を読む") {
	Loader loader;
	LoadResult result = loader.Load(FixturePath(_T("cmyk.jpg")));
	REQUIRE(result.Image);
	CHECK(result.Image->OrigWidth() == 160);
	CHECK(result.Image->OrigHeight() == 120);
}

TEST_CASE("SVG と SVGZ を同じ色で描画する") {
	Loader loader;
	for (LPCTSTR name : { _T("plain.svg"), _T("plain.svgz") }) {
		CAPTURE(ToUtf8(name));
		LoadResult result = loader.Load(FixturePath(name));
		CHECK_UNARY(result.Image != nullptr);
		if (result.Image) {
			CHECK(result.Image->GetImageFormat() == IF_SVG);
			CheckQuadrants(*result.Image, 0, 1.0, 0);
		}
	}
}

TEST_CASE("EXIF の向きに従って回転する") {
	Loader loader;
	LoadResult result = loader.Load(FixturePath(_T("exif-rotated.jpg")));
	REQUIRE(result.Image);
	CHECK(result.Image->IsRotationByEXIF());
	CHECK(result.Image->OrigWidth() == 160);
	CHECK(result.Image->OrigHeight() == 120);
	CheckQuadrants(*result.Image);
}

TEST_CASE("半透明の画素を背景色と合成する") {
	Loader loader;
	for (LPCTSTR name : { _T("alpha.png"), _T("alpha-large.png") }) {
		CAPTURE(ToUtf8(name));
		LoadResult result = loader.Load(FixturePath(name));
		REQUIRE(result.Image);
		CheckQuadrants(*result.Image, 0, 128 / 255.0, 1);
	}
}

static const LPCTSTR ANIMATIONS[] = {
	_T("animated.png"), _T("animated-default-image.png"), _T("animated.gif"), _T("animated.webp"), _T("animated.jxl"), _T("animated.avif")
};

static void CheckFrame(Loader& loader, LPCTSTR name, int frame) {
	CAPTURE(ToUtf8(name));
	CAPTURE(frame);
	LoadResult result = loader.Load(FixturePath(name), frame);
	CHECK_UNARY(result.Image != nullptr);
	if (result.Image) {
		CHECK(result.Image->IsAnimation());
		CHECK(result.Image->NumberOfFrames() == 3);
		CHECK(result.Image->FrameTimeMs() == 100);
		CheckQuadrants(*result.Image, frame);
	}
}

TEST_CASE("アニメーションの全フレームを順に読み、先頭へ戻る") {
	for (LPCTSTR name : ANIMATIONS) {
		Loader loader;
		for (int frame : { 0, 1, 2, 0 }) {
			CheckFrame(loader, name, frame);
		}
	}
}

TEST_CASE("アニメーションのフレームを、順番によらず番号どおりに読む") {
	for (LPCTSTR name : ANIMATIONS) {
		Loader loader;
		for (int frame : { 2, 0, 2, 1, 1 }) {
			CheckFrame(loader, name, frame);
		}
	}
}

TEST_CASE("別のスレッドが読み込んでも、アニメーションのフレームが入れ替わらない") {
	for (LPCTSTR name : ANIMATIONS) {
		Loader playing, other;
		for (int frame : { 0, 1, 2, 0 }) {
			CheckFrame(playing, name, frame);
			CheckFrame(other, name, 0);
			CHECK_UNARY(other.Load(FixturePath(_T("baseline.jpg"))).Image != nullptr);
		}
	}
}

// リトルエンディアンの整数の追加
static void Put(Bytes& data, unsigned int value, int size) {
	for (int i = 0; i < size; i++) {
		data.push_back((unsigned char)(value >> (8 * i)));
	}
}

// 表示時間のタグを持つ、無圧縮 RGB の複数ページの TIFF
static Bytes MultiPageTiff(int pages, int delay) {
	const int size = 8, pixelBytes = size * size * 3, tags = 10;
	const unsigned int bitsOffset = 8, stripOffset = bitsOffset + 6, firstIfd = stripOffset + pixelBytes;
	Bytes data = { 'I', 'I', 42, 0 };
	Put(data, firstIfd, 4);
	for (int i = 0; i < 3; i++) {
		Put(data, 8, 2);
	}
	data.insert(data.end(), pixelBytes, 0x80);
	for (int page = 0; page < pages; page++) {
		Put(data, tags, 2);
		// タグ番号、型（3 は SHORT、4 は LONG）、個数、値
		const unsigned int entries[tags][4] = {
			{ 0x100, 3, 1, size }, { 0x101, 3, 1, size }, { 0x102, 3, 3, bitsOffset }, { 0x103, 3, 1, 1 },
			{ 0x106, 3, 1, 2 }, { 0x111, 4, 1, stripOffset }, { 0x115, 3, 1, 3 }, { 0x116, 3, 1, size },
			{ 0x117, 4, 1, pixelBytes }, { 0x5100, 4, 1, (unsigned int)delay },
		};
		for (const auto& entry : entries) {
			Put(data, entry[0], 2);
			Put(data, entry[1], 2);
			Put(data, entry[2], 4);
			Put(data, entry[3], 4);
		}
		Put(data, page + 1 < pages ? (unsigned int)data.size() + 4 : 0, 4);
	}
	return data;
}

TEST_CASE("表示時間の要素数がページ数より少ない TIFF は、範囲外を読まずに既定の表示時間にする") {
	TempDir temp;
	Loader loader;
	// ページを多くして、範囲外の読み取りが値に表れやすくする
	const int pages = 1000;
	CString path = temp.Write(_T("pages.tif"), MultiPageTiff(pages, 7));
	LoadResult first = loader.Load(path, 0);
	REQUIRE(first.Image);
	CHECK(first.Image->FrameTimeMs() == 70);
	LoadResult last = loader.Load(path, pages - 1);
	REQUIRE(last.Image);
	CHECK(last.Image->FrameTimeMs() == 100);
}

// グレースケールの画像の各画素の B、G、R が、左上から順に values と一致するかの検査
static void CheckGray(CJPEGImage& image, int width, int height, const Bytes& values) {
	REQUIRE(image.OrigWidth() == width);
	REQUIRE(image.OrigHeight() == height);
	int channels = image.OriginalChannels();
	int stride = Helpers::DoPadding(width * channels, 4);
	const unsigned char* pixels = (const unsigned char*)image.OriginalPixels();
	REQUIRE(pixels != NULL);
	for (int i = 0; i < width * height; i++) {
		CAPTURE(i);
		const unsigned char* bgr = pixels + (size_t)(i / width) * stride + (i % width) * channels;
		for (int c = 0; c < 3; c++) {
			CHECK((int)bgr[c] == (int)values[i]);
		}
	}
}

TEST_CASE("PSD の RLE の無操作バイトは、画素を進めない") {
	TempDir temp;
	Loader loader;
	// 行バイト数 3、行データは無操作の 1 バイトと 0x50 の 4 回の繰り返し
	Bytes psd = GrayPsd(1, 1, 1, 4, 1, { 0, 3, 0x80, 0xfd, 0x50 });
	LoadResult result = loader.Load(temp.Write(_T("noop.psd"), psd));
	REQUIRE(result.Image);
	CheckGray(*result.Image, 4, 1, Bytes(4, 0x50));
}

TEST_CASE("グレースケールの PSD を、元の明るさで読む") {
	const Bytes pixels = { 0x0a, 0x14, 0x1e, 0x28, 0x32, 0x3c, 0x46, 0x50, 0x5a, 0x64 };
	TempDir temp;
	Loader loader;
	LoadResult result = loader.Load(temp.Write(_T("gray.psd"), GrayPsd(1, 1, 2, 5, 0, pixels)));
	REQUIRE(result.Image);
	CheckGray(*result.Image, 5, 2, pixels);
}

// 4x2 の BMP。extra は情報ヘッダーの後ろに続くパレットか色のマスク
static Bytes Bmp(int bits, unsigned int compression, const Bytes& extra, const Bytes& pixels) {
	const unsigned int offset = 14 + 40 + (unsigned int)extra.size();
	Bytes data = { 'B', 'M' };
	Put(data, offset + (unsigned int)pixels.size(), 4);
	Put(data, 0, 4);
	Put(data, offset, 4);
	Put(data, 40, 4);
	Put(data, 4, 4);
	Put(data, 2, 4);
	Put(data, 1, 2);
	Put(data, bits, 2);
	Put(data, compression, 4);
	Put(data, (unsigned int)pixels.size(), 4);
	for (int i = 0; i < 4; i++) {
		Put(data, 0, 4);
	}
	data.insert(data.end(), extra.begin(), extra.end());
	data.insert(data.end(), pixels.begin(), pixels.end());
	return data;
}

TEST_CASE("RLE8 の BMP を、パレットの色で読む") {
	Bytes palette;
	for (int i = 0; i < 256; i++) {
		Put(palette, (i * 20 & 0xff) * 0x010101, 4);
	}
	// 長さ 1 のランを 4 個並べた行を 2 つ。下の行が先に並ぶ
	Bytes pixels;
	for (int row = 0; row < 2; row++) {
		for (int x = 0; x < 4; x++) {
			pixels.insert(pixels.end(), { 1, (unsigned char)(row * 4 + x + 1) });
		}
		pixels.insert(pixels.end(), { 0, 0 });
	}
	pixels.insert(pixels.end(), { 0, 1 });
	TempDir temp;
	Loader loader;
	LoadResult result = loader.Load(temp.Write(_T("rle8.bmp"), Bmp(8, 1, palette, pixels)));
	REQUIRE(result.Image);
	CheckGray(*result.Image, 4, 2, { 100, 120, 140, 160, 20, 40, 60, 80 });
}

TEST_CASE("色のマスクを持つ 32 ビットの BMP で、赤い画素を赤く読む") {
	struct { LPCTSTR Name; unsigned int Red, Blue; } cases[] = {
		{ _T("swapped.bmp"), 0x000000ff, 0x00ff0000 },
		{ _T("standard.bmp"), 0x00ff0000, 0x000000ff },
	};
	TempDir temp;
	Loader loader;
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		Bytes masks, pixels;
		Put(masks, c.Red, 4);
		Put(masks, 0x0000ff00, 4);
		Put(masks, c.Blue, 4);
		for (int i = 0; i < 8; i++) {
			Put(pixels, c.Red, 4);
		}
		LoadResult result = loader.Load(temp.Write(c.Name, Bmp(32, 3, masks, pixels)));
		REQUIRE(result.Image);
		const unsigned char* bgr = (const unsigned char*)result.Image->OriginalPixels();
		CHECK((int)bgr[0] == 0);
		CHECK((int)bgr[1] == 0);
		CHECK((int)bgr[2] == 255);
	}
}

// 2x2 の 24 ビットの TGA。mapType はカラーマップの種別、mapLength はカラーマップの長さの欄
static Bytes Tga(unsigned char type, unsigned char mapType, unsigned char mapLength) {
	Bytes data = { 0, mapType, type, 0, 0, mapLength, 0, (unsigned char)(mapLength == 0 ? 0 : 24), 0, 0, 0, 0, 2, 0, 2, 0, 24, 0x20 };
	if (mapType == 1) {
		data.insert(data.end(), (size_t)mapLength * 3, 0xff);
	}
	if (type == 10) {
		data.push_back(3);	// 4 画素をそのまま並べるパケット
	}
	data.insert(data.end(), { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 });
	return data;
}

TEST_CASE("カラーマップを使わないフルカラーの TGA は、カラーマップの有無で画素が変わらない") {
	struct { LPCTSTR Name; unsigned char Type, MapType, MapLength; } cases[] = {
		{ _T("map.tga"), 2, 1, 2 },
		{ _T("map-rle.tga"), 10, 1, 2 },
		{ _T("length-only.tga"), 2, 0, 2 },
	};
	TempDir temp;
	Loader loader;
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		LoadResult expected = loader.Load(temp.Write(_T("plain.tga"), Tga(c.Type, 0, 0)));
		loader.Release(temp.Path(_T("plain.tga")));
		LoadResult actual = loader.Load(temp.Write(c.Name, Tga(c.Type, c.MapType, c.MapLength)));
		REQUIRE(expected.Image);
		REQUIRE(actual.Image);
		const unsigned char* want = (const unsigned char*)expected.Image->OriginalPixels();
		const unsigned char* got = (const unsigned char*)actual.Image->OriginalPixels();
		const int stride = Helpers::DoPadding(2 * 3, 4);
		for (int row = 0; row < 2; row++) {
			CHECK(memcmp(got + row * stride, want + row * stride, 2 * 3) == 0);
		}
	}
}

static void CheckCameraModel(Loader& loader, LPCTSTR path) {
	LoadResult result = loader.Load(path);
	REQUIRE(result.Image);
	REQUIRE_UNARY(result.Image->GetEXIFReader() != nullptr);
	CHECK(ToUtf8(result.Image->GetEXIFReader()->GetCameraModel()) == "Test Camera");
}

TEST_CASE("HEIC の EXIF は、TIFF の前の識別子の有無によらず読める") {
	Loader loader;
	CheckCameraModel(loader, FixturePath(_T("exif.heic")));

	// TIFF ヘッダーまでのオフセット 6 と、その後ろの識別子
	const Bytes pattern = { 0, 0, 0, 6, 'E', 'x', 'i', 'f', 0, 0 };
	Bytes data = ReadBytes(FixturePath(_T("exif.heic")));
	auto found = std::search(data.begin(), data.end(), pattern.begin(), pattern.end());
	REQUIRE(found != data.end());
	// 識別子を除いて TIFF を詰め、ファイルの長さは変えない
	found[3] = 0;
	data.erase(found + 4, found + 10);
	data.insert(data.end(), 6, 0);
	TempDir temp;
	CheckCameraModel(loader, temp.Write(_T("plain-tiff.heic"), data));
}

// 文字列のバイト列
static Bytes Text(const std::string& text) {
	return Bytes(text.begin(), text.end());
}

TEST_CASE("極端に細長い SVG を、1 画素以上の大きさで読む") {
	TempDir temp;
	Loader loader;
	struct { LPCTSTR Name; const char* Width; const char* Height; } cases[] = {
		{ _T("tall.svg"), "1", "100000" },
		{ _T("wide.svg"), "100000", "1" },
	};
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		std::string svg = std::string("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"") + c.Width + "\" height=\"" + c.Height +
			"\"><rect width=\"100%\" height=\"100%\" fill=\"red\"/></svg>";
		LoadResult result = loader.Load(temp.Write(c.Name, Text(svg)));
		CHECK_UNARY(result.Image != nullptr);
		if (result.Image) {
			CHECK(result.Image->OrigWidth() >= 1);
			CHECK(result.Image->OrigHeight() >= 1);
		}
	}
}
