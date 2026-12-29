#include "support.h"
#include "SaveImage.h"

static const CImageProcessingParams NO_PROCESSING(0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);

TEST_CASE("保存した画像を読み直すと、元の色と寸法になる") {
	struct { LPCTSTR Name; bool Lossless; int Tolerance; } cases[] = {
		{ _T("saved.jpg"), false, 12 },
		{ _T("saved.webp"), false, 12 },
		{ _T("lossless.webp"), true, 0 },
		{ _T("saved.png"), false, 0 },
		{ _T("saved.bmp"), false, 0 },
		{ _T("saved.tif"), false, 0 },
		{ _T("saved.qoi"), false, 0 },
	};
	TempDir temp;
	Loader loader;
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		LoadResult original = loader.Load(FixturePath(_T("rgb.png")));
		REQUIRE(original.Image);
		CString path = temp.Path(c.Name);
		CHECK(CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, c.Lossless, false));
		LoadResult saved = loader.Load(path);
		CHECK_UNARY(saved.Image != nullptr);
		if (saved.Image) {
			CHECK(saved.Image->OrigWidth() == 160);
			CHECK(saved.Image->OrigHeight() == 120);
			CheckQuadrants(*saved.Image, 0, 1.0, c.Tolerance);
		}
	}
}

TEST_CASE("EXIF で回転した JPEG を保存すると、画素が回転済みになり、二重に回転しない") {
	TempDir temp;
	Loader loader;
	LoadResult original = loader.Load(FixturePath(_T("exif-rotated.jpg")));
	REQUIRE(original.Image);
	CString path = temp.Path(_T("saved.jpg"));
	REQUIRE(CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false));
	LoadResult saved = loader.Load(path);
	REQUIRE(saved.Image);
	CHECK(saved.Image->OrigWidth() == 160);
	CHECK(saved.Image->OrigHeight() == 120);
	CheckQuadrants(*saved.Image);
}

TEST_CASE("書き込めない場所への保存は失敗を返す") {
	TempDir temp;
	Loader loader;
	LoadResult original = loader.Load(FixturePath(_T("rgb.png")));
	REQUIRE(original.Image);
	for (LPCTSTR name : { _T("missing\\a.jpg"), _T("missing\\a.png"), _T("missing\\a.webp"), _T("missing\\a.qoi") }) {
		CAPTURE(ToUtf8(name));
		CHECK_FALSE(CSaveImage::SaveImage(temp.Path(name), original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false));
	}
}
