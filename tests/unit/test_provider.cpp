#include "support.h"
#include "JPEGProvider.h"
#include "ProcessParams.h"

// Loader::Load と同じ値の読み込みの指定
static CProcessParams Params() {
	CImageProcessingParams processing(0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
	return CProcessParams(640, 480, CSize(1920, 1080), CRotationParams(0), 0, -1.0,
		Helpers::ZM_FitToScreenNoZoom, CPoint(0, 0), processing, PFLAG_HighQualityResampling);
}

// 先読みをしない読み込みの要求
static CJPEGImage* Request(CJPEGProvider& provider, LPCTSTR path, int frame = 0) {
	bool outOfMemory, exceptionError;
	return provider.RequestImage(NULL, CJPEGProvider::NONE, path, frame, Params(), outOfMemory, exceptionError);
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
