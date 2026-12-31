#include "support.h"
#include "FileList.h"
#include "JPEGImage.h"
#include "JPEGProvider.h"
#include "ProcessParams.h"
#include <thread>
#include <winioctl.h>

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

// デコードに時間がかかる、4000x3000 の 24 ビット無圧縮 TGA
static Bytes LargeTga() {
	Bytes tga = { 0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xa0, 0x0f, 0xb8, 0x0b, 24, 0x20 };
	tga.resize(tga.size() + 36000000);
	return tga;
}

TEST_CASE("アニメーション GIF は、次のフレームの先読みが残っていても、解放した後に削除できる") {
	TempDir temp;
	CString a = temp.Write(_T("a.png"), ReadBytes(FixturePath(_T("rgb.png"))));
	temp.Write(_T("b.tga"), LargeTga());
	CString gif = temp.Write(_T("d.gif"), ReadBytes(FixturePath(_T("animated.gif"))));
	CFileList list(a, Helpers::FS_FileName, true, true);
	CJPEGProvider provider(NULL, 1, 8);
	CJPEGImage* image = Request(provider, gif);
	REQUIRE_UNARY(image != nullptr);
	provider.NotifyNotUsed(image);
	image = Request(provider, a, 0, &list);
	REQUIRE_UNARY(image != nullptr);
	::Sleep(10);
	provider.NotifyNotUsed(image);
	list.Last();
	image = Request(provider, gif, 0, &list);
	REQUIRE_UNARY(image != nullptr);
	provider.NotifyNotUsed(image);
	provider.ClearRequest(image, true);
	::Sleep(1000);
	CHECK_UNARY(::DeleteFile(gif));
}

// ほかの処理がファイルを開こうとすると、Release を呼ぶまで待たせるロック
class OpenBlocker {
public:
	OpenBlocker(LPCTSTR path) {
		m_overlapped.hEvent = ::CreateEvent(NULL, TRUE, FALSE, NULL);
		m_file = ::CreateFile(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
			OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
		REQUIRE(m_file != INVALID_HANDLE_VALUE);
		REQUIRE_FALSE(::DeviceIoControl(m_file, FSCTL_REQUEST_BATCH_OPLOCK, NULL, 0, NULL, 0, NULL, &m_overlapped));
		REQUIRE(::GetLastError() == ERROR_IO_PENDING);
	}
	~OpenBlocker() {
		Release();
		::CloseHandle(m_overlapped.hEvent);
	}
	// ほかの処理が開こうとして待ち始めるまでの待機
	bool WaitUntilBlocking() { return ::WaitForSingleObject(m_overlapped.hEvent, 10000) == WAIT_OBJECT_0; }
	void Release() {
		if (m_file != INVALID_HANDLE_VALUE) {
			::CloseHandle(m_file);
			m_file = INVALID_HANDLE_VALUE;
		}
	}
private:
	HANDLE m_file;
	OVERLAPPED m_overlapped = {};
};

TEST_CASE("アニメーションがキャッシュにあっても、全消去は無関係な先読みの完了を待たず、ファイルを閉じる") {
	TempDir temp;
	const Bytes png = ReadBytes(FixturePath(_T("rgb.png")));
	CString a = temp.Write(_T("a.png"), png);
	CString b = temp.Write(_T("b.png"), png);
	CString gif = temp.Write(_T("d.gif"), ReadBytes(FixturePath(_T("animated.gif"))));
	CFileList list(a, Helpers::FS_FileName, true, true);
	CJPEGProvider provider(NULL, 2, 8);
	OpenBlocker blocker(b);
	CJPEGImage* image = Request(provider, a, 0, &list);
	REQUIRE_UNARY(image != nullptr);
	provider.NotifyNotUsed(image);
	image = Request(provider, gif);
	REQUIRE_UNARY(image != nullptr);
	REQUIRE(image->IsAnimation());
	provider.NotifyNotUsed(image);
	REQUIRE(blocker.WaitUntilBlocking());
	CHECK_FALSE(::DeleteFile(gif));

	HANDLE cleared = ::CreateEvent(NULL, TRUE, FALSE, NULL);
	bool waited = false;
	std::thread watchdog([&] {
		waited = ::WaitForSingleObject(cleared, 3000) != WAIT_OBJECT_0;
		if (waited) {
			blocker.Release();
		}
	});
	provider.ClearAllRequests();
	::SetEvent(cleared);
	watchdog.join();
	::CloseHandle(cleared);
	CHECK_FALSE(waited);

	bool deleted = false;
	for (int i = 0; i < 100 && !deleted; i++) {
		deleted = ::DeleteFile(gif) != 0;
		::Sleep(20);
	}
	CHECK(deleted);
}
