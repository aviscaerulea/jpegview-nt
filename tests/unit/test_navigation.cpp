#include "support.h"
#include "DirectoryWatcher.h"
#include "FileList.h"
#include "KeyMap.h"

static std::vector<std::string> Titles(CFileList& list) {
	std::vector<std::string> titles;
	for (const CFileDesc& file : list.GetFileList()) {
		titles.push_back(ToUtf8(file.GetTitle()));
	}
	return titles;
}

TEST_CASE("フォルダーの画像だけを、数字を数値とみなした名前順に並べる") {
	TempDir temp;
	Bytes data(1, 0);
	for (LPCTSTR name : { _T("img10.jpg"), _T("img2.png"), _T("img1.webp"), _T("note.txt"), _T("日本語.jxl") }) {
		temp.Write(name, data);
	}
	CDirectoryWatcher watcher(NULL);
	CFileList list(temp.Path(_T("img2.png")), watcher, Helpers::FS_FileName, true, true);
	CHECK(Titles(list) == std::vector<std::string>{ "img1.webp", "img2.png", "img10.jpg", "日本語.jxl" });
	CHECK(ToUtf8(list.CurrentFileTitle()) == "img2.png");

	list.Next();
	CHECK(ToUtf8(list.CurrentFileTitle()) == "img10.jpg");
	list.Prev();
	list.Prev();
	CHECK(ToUtf8(list.CurrentFileTitle()) == "img1.webp");

	list.SetSorting(Helpers::FS_FileName, false);
	CHECK(Titles(list).front() == "日本語.jxl");
}

TEST_CASE("キーの表記と内部のキーコードを相互に変換する") {
	CHECK(CKeyMap::GetVirtualKeyCode(_T("Esc")) == VK_ESCAPE);
	CHECK(CKeyMap::GetVirtualKeyCode(_T("F11")) == VK_F11);
	int combined = CKeyMap::GetCombinedKeyCode('P', false, true, true);
	CHECK(ToUtf8(CKeyMap::GetShortcutKey(combined)) == "Ctrl+Shift+P");
}
