#include "support.h"
#include "SaveImage.h"
#include <thread>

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

TEST_CASE("圧縮に失敗したら、既存のファイルを残して失敗を返す") {
	// WebP の上限は 16383 画素
	Bytes tga = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10, 0x40, 0x10, 0x00, 0x18, 0x20 };
	tga.resize(tga.size() + 16400 * 16 * 3);
	TempDir temp;
	Loader loader;
	LoadResult original = loader.Load(temp.Write(_T("wide.tga"), tga));
	REQUIRE(original.Image);
	const Bytes content = { 1, 2, 3 };
	CString path = temp.Write(_T("saved.webp"), content);
	CHECK_FALSE(CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false));
	CHECK(ReadBytes(path) == content);
}

TEST_CASE("書き込みに失敗したら、既存のファイルを残して失敗を返す") {
	TempDir temp;
	Loader loader;
	LoadResult original = loader.Load(FixturePath(_T("rgb.png")));
	REQUIRE(original.Image);
	const Bytes content = { 1, 2, 3 };
	for (LPCTSTR name : { _T("saved.jpg"), _T("saved.webp"), _T("saved.qoi"), _T("saved.png") }) {
		CAPTURE(ToUtf8(name));
		CString path = temp.Write(name, content);
		// 先頭の 1 バイトのロックで、ファイルを開けても書き込めない状態にする
		HANDLE file = ::CreateFile(path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
		REQUIRE(file != INVALID_HANDLE_VALUE);
		REQUIRE(::LockFile(file, 0, 0, 1, 0));
		CHECK_FALSE(CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false));
		::UnlockFile(file, 0, 0, 1, 0);
		::CloseHandle(file);
		CHECK(ReadBytes(path) == content);
	}
	CFindFile find;
	CHECK_FALSE(find.FindFile(temp.Path(_T("jpv?.tmp"))));
}

TEST_CASE("同じ名前へ 2 回保存しても、上書きできる") {
	TempDir temp;
	Loader loader;
	LoadResult original = loader.Load(FixturePath(_T("rgb.png")));
	REQUIRE(original.Image);
	for (LPCTSTR name : { _T("saved.jpg"), _T("saved.webp"), _T("saved.qoi"), _T("saved.png") }) {
		CAPTURE(ToUtf8(name));
		CString path = temp.Path(name);
		for (int i = 0; i < 2; i++) {
			CHECK(CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false));
		}
		loader.Release(path);
		LoadResult saved = loader.Load(path);
		CHECK_UNARY(saved.Image != nullptr);
		if (saved.Image) {
			CheckQuadrants(*saved.Image);
		}
	}
	CFindFile find;
	CHECK_FALSE(find.FindFile(temp.Path(_T("jpv?.tmp"))));
}

TEST_CASE("同じフォルダーへ同時に保存しても、画像が入れ替わらない") {
	TempDir temp;
	Loader loader;
	LoadResult smallSource = loader.Load(FixturePath(_T("rgb.png")));
	LoadResult largeSource = loader.Load(FixturePath(_T("alpha-large.png")));
	REQUIRE(smallSource.Image);
	REQUIRE(largeSource.Image);
	CString smallPath = temp.Path(_T("small.webp"));
	CString largePath = temp.Path(_T("large.png"));
	for (int i = 0; i < 20; i++) {
		CAPTURE(i);
		bool smallSaved = false, largeSaved = false;
		std::thread first([&] {
			smallSaved = CSaveImage::SaveImage(smallPath, smallSource.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false);
		});
		std::thread second([&] {
			largeSaved = CSaveImage::SaveImage(largePath, largeSource.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false);
		});
		first.join();
		second.join();
		CHECK(smallSaved);
		CHECK(largeSaved);
		{
			LoadResult savedSmall = loader.Load(smallPath);
			LoadResult savedLarge = loader.Load(largePath);
			CHECK_UNARY(savedSmall.Image != nullptr);
			CHECK_UNARY(savedLarge.Image != nullptr);
			if (savedSmall.Image) {
				CHECK(savedSmall.Image->OrigWidth() == 160);
			}
			if (savedLarge.Image) {
				CHECK(savedLarge.Image->OrigWidth() == 800);
			}
		}
		loader.Release(smallPath);
		loader.Release(largePath);
		::DeleteFile(smallPath);
		::DeleteFile(largePath);
	}
	CFindFile find;
	CHECK_FALSE(find.FindFile(temp.Path(_T("jpv?.tmp"))));
}

TEST_CASE("削除待ちの一時ファイルがあっても、保存できる") {
	TempDir temp;
	Loader loader;
	LoadResult original = loader.Load(FixturePath(_T("rgb.png")));
	REQUIRE(original.Image);
	const CString pending = temp.Path(_T("jpv0.tmp"));
	const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
	// 削除を予約したハンドルを先に閉じ、もう 1 つのハンドルで名前を削除待ちのまま残す
	HANDLE deleting = ::CreateFile(pending, GENERIC_WRITE, share, NULL, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, NULL);
	HANDLE holding = ::CreateFile(pending, GENERIC_READ, share, NULL, OPEN_EXISTING, 0, NULL);
	::CloseHandle(deleting);
	HANDLE blocked = ::CreateFile(pending, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
	const DWORD error = ::GetLastError();
	const CString path = temp.Path(_T("saved.png"));
	const bool created = CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false);
	const bool replaced = CSaveImage::SaveImage(path, original.Image.get(), NO_PROCESSING, PFLAG_None, true, false, false);
	::CloseHandle(holding);
	CHECK_UNARY(holding != INVALID_HANDLE_VALUE);
	CHECK_UNARY(blocked == INVALID_HANDLE_VALUE);
	CHECK(error == ERROR_ACCESS_DENIED);
	CHECK(created);
	CHECK(replaced);
}
