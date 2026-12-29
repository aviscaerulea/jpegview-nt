#include "support.h"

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
