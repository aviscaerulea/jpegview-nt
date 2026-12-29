#include "support.h"
#include "FileList.h"
#include "JPEGImage.h"
#include "JPEGProvider.h"
#include "ProcessParams.h"

// Loader::Load と同じ値の読み込みの指定
static CProcessParams Params() {
	CImageProcessingParams processing(0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
	return CProcessParams(640, 480, CSize(1920, 1080), CRotationParams(0), 0, -1.0,
		Helpers::ZM_FitToScreenNoZoom, CPoint(0, 0), processing, PFLAG_HighQualityResampling);
}

// 読み込みの要求。list を渡すと前方向の先読みをし、渡さなければ先読みをしない
static CJPEGImage* Request(CJPEGProvider& provider, LPCTSTR path, int frame = 0, CFileList* list = NULL) {
	bool outOfMemory, exceptionError;
	CJPEGProvider::EReadAheadDirection direction = list == NULL ? CJPEGProvider::NONE : CJPEGProvider::FORWARD;
	return provider.RequestImage(list, direction, path, frame, Params(), outOfMemory, exceptionError);
}

TEST_CASE("読み込みに失敗した画像は、キャッシュの枠を占め続けない") {
	TempDir temp;
	const Bytes png = ReadBytes(FixturePath(_T("rgb.png")));
	CString first = temp.Write(_T("broken1.png"), Bytes(1, 0));
	CString second = temp.Write(_T("broken2.png"), Bytes(1, 0));
	CString a = temp.Write(_T("a.png"), png);
	CString b = temp.Write(_T("b.png"), png);
	CJPEGProvider provider(NULL, 1, 3);
	CHECK_UNARY(Request(provider, first) == nullptr);
	provider.NotifyNotUsed(NULL);
	CHECK_UNARY(Request(provider, second) == nullptr);
	provider.NotifyNotUsed(NULL);
	CJPEGImage* imageA = Request(provider, a);
	REQUIRE_UNARY(imageA != nullptr);
	provider.NotifyNotUsed(imageA);
	CJPEGImage* imageB = Request(provider, b);
	REQUIRE_UNARY(imageB != nullptr);
	// ファイルを消すと、キャッシュに残っている場合だけ画像が返る
	REQUIRE(::DeleteFile(a));
	provider.NotifyNotUsed(imageB);
	imageA = Request(provider, a);
	CHECK_UNARY(imageA != nullptr);
	provider.NotifyNotUsed(imageA);
}

TEST_CASE("読み込みに失敗したファイルを直すと、全消去の後の再要求で読める") {
	TempDir temp;
	CString path = temp.Write(_T("broken.png"), Bytes(1, 0));
	CJPEGProvider provider(NULL, 1, 3);
	CHECK_UNARY(Request(provider, path) == nullptr);
	provider.NotifyNotUsed(NULL);
	temp.Write(_T("broken.png"), ReadBytes(FixturePath(_T("rgb.png"))));
	provider.ClearAllRequests();
	CJPEGImage* image = Request(provider, path);
	CHECK_UNARY(image != nullptr);
	provider.NotifyNotUsed(image);
}

TEST_CASE("書き換えたアニメーションは、全消去の後に新しい内容を読む") {
	struct { LPCTSTR Animation; LPCTSTR Still; } cases[] = {
		{ _T("animated.webp"), _T("lossless.webp") },
		{ _T("animated.png"), _T("rgb.png") },
	};
	TempDir temp;
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Animation));
		CString path = temp.Write(c.Animation, ReadBytes(FixturePath(c.Animation)));
		CJPEGProvider provider(NULL, 1, 3);
		for (int frame : { 0, 1 }) {
			CJPEGImage* image = Request(provider, path, frame);
			REQUIRE_UNARY(image != nullptr);
			CHECK(image->IsAnimation());
			provider.NotifyNotUsed(image);
		}
		temp.Write(c.Animation, ReadBytes(FixturePath(c.Still)));
		provider.ClearAllRequests();
		CJPEGImage* image = Request(provider, path);
		REQUIRE_UNARY(image != nullptr);
		CHECK_FALSE(image->IsAnimation());
		provider.NotifyNotUsed(image);
	}
}

TEST_CASE("読み終えた先読みの画像は、全消去の後に新しい内容を読む") {
	TempDir temp;
	const Bytes png = ReadBytes(FixturePath(_T("rgb.png")));
	CString a = temp.Write(_T("a.png"), png);
	CString b = temp.Write(_T("b.png"), png);
	CFileList list(a, Helpers::FS_FileName, true, true);
	CJPEGProvider provider(NULL, 1, 3);
	CJPEGImage* imageA = Request(provider, a, 0, &list);
	REQUIRE_UNARY(imageA != nullptr);
	::Sleep(1000);
	provider.NotifyNotUsed(imageA);
	temp.Write(_T("b.png"), ReadBytes(FixturePath(_T("alpha-large.png"))));
	provider.ClearAllRequests();
	CJPEGImage* imageB = Request(provider, b);
	REQUIRE_UNARY(imageB != nullptr);
	CHECK(imageB->OrigWidth() == 800);
	provider.NotifyNotUsed(imageB);
}
