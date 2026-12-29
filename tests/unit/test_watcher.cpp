#include "support.h"
#include "DirectoryWatcher.h"
#include "MessageDef.h"

// 通知を受けるウィンドウの作成
static HWND CreateNotifyWindow() {
	return ::CreateWindow(_T("STATIC"), NULL, 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL);
}

// フォルダーに足したファイルの通知が届くかの判定。folder は末尾が \ の絶対パスで、作ったファイルは戻る前に消す
static bool NotifiesAddedFile(HWND window, const CString& folder) {
	MSG msg;
	while (::PeekMessage(&msg, window, WM_ACTIVE_DIRECTORY_FILELIST_CHANGED, WM_ACTIVE_DIRECTORY_FILELIST_CHANGED, PM_REMOVE)) {
	}
	std::vector<CString> files;
	bool notified = false;
	for (int i = 0; i < 10 && !notified; i++) {
		CString path;
		path.Format(_T("%s%d.png"), (LPCTSTR)folder, i);
		HANDLE file = ::CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
		if (file != INVALID_HANDLE_VALUE) {
			::CloseHandle(file);
			files.push_back(path);
		}
		for (int waited = 0; waited < 500 && !notified; waited += 20) {
			notified = ::PeekMessage(&msg, window, WM_ACTIVE_DIRECTORY_FILELIST_CHANGED, WM_ACTIVE_DIRECTORY_FILELIST_CHANGED, PM_REMOVE) != 0;
			if (!notified) {
				::Sleep(20);
			}
		}
	}
	for (const CString& path : files) {
		::DeleteFile(path);
	}
	return notified;
}

TEST_CASE("ドライブ直下を、カレントフォルダーによらず監視する") {
	TempDir temp;
	const CString folder = temp.Path(_T(""));
	const CString drive = folder.Left(2);
	HWND window = CreateNotifyWindow();
	REQUIRE(window != NULL);
	TCHAR previous[MAX_PATH];
	::GetCurrentDirectory(MAX_PATH, previous);
	bool moved = ::SetCurrentDirectory(folder) != 0;
	bool notifiedByDrive = false, notifiedByFolder = false;
	{
		CDirectoryWatcher watcher(window);
		watcher.SetCurrentDirectory(drive);
		notifiedByDrive = NotifiesAddedFile(window, folder);
		watcher.SetCurrentDirectory(folder);
		notifiedByFolder = NotifiesAddedFile(window, folder);
	}
	::SetCurrentDirectory(previous);
	::DestroyWindow(window);
	CHECK_UNARY(moved);
	CHECK_FALSE(notifiedByDrive);
	CHECK_UNARY(notifiedByFolder);
}

TEST_CASE("作り直したフォルダーを、指定すると監視し直す") {
	TempDir temp;
	const CString sub = temp.Path(_T("sub"));
	const CString folder = temp.Path(_T("sub\\"));
	REQUIRE(::CreateDirectory(sub, NULL));
	HWND window = CreateNotifyWindow();
	REQUIRE(window != NULL);
	bool notifiedBefore = false, removed = false, created = false, notifiedAfter = false;
	{
		CDirectoryWatcher watcher(window);
		watcher.SetCurrentDirectory(sub);
		notifiedBefore = NotifiesAddedFile(window, folder);
		removed = ::RemoveDirectory(sub) != 0;
		::Sleep(2000);
		created = ::CreateDirectory(sub, NULL) != 0;
		watcher.SetCurrentDirectory(sub, true);
		notifiedAfter = NotifiesAddedFile(window, folder);
	}
	::RemoveDirectory(sub);
	::DestroyWindow(window);
	CHECK_UNARY(notifiedBefore);
	CHECK_UNARY(removed);
	CHECK_UNARY(created);
	CHECK_UNARY(notifiedAfter);
}
