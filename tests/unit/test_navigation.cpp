#include "support.h"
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
	CFileList list(temp.Path(_T("img2.png")), Helpers::FS_FileName, true, true);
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

TEST_CASE("画像のパスを並べたリストを、行の形や長さによらず読む") {
	TempDir temp;
	Bytes data(1, 0);
	const std::string first = ToUtf8(temp.Write(_T("a.png"), data));
	const std::string second = ToUtf8(temp.Write(_T("b.png"), data));
	const std::string paths = first + "\r\n" + second + "\r\n";
	// 64 バイトに収まらない長い一時フォルダーでは、相対パスを使う
	const std::string shortList = first.size() + 2 < 64 ? first + "\r\n" : ".\\a.png\r\n";
	struct { LPCTSTR Name; std::string Content; std::vector<std::string> Titles; } cases[] = {
		{ _T("no-tag.txt"), "encoding=\"utf-8\"\r\n" + paths, { "a.png", "b.png" } },
		{ _T("short.txt"), shortList, { "a.png" } },
		{ _T("xml.txt"), "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n" + paths, { "a.png", "b.png" } },
	};
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		CString path = temp.Write(c.Name, Bytes(c.Content.begin(), c.Content.end()));
		CFileList list(path, Helpers::FS_FileName, true, true);
		CHECK(Titles(list) == c.Titles);
	}
}

TEST_CASE("MAX_PATH 以上の長いパスの削除は、失敗を返す") {
	TempDir temp;
	CFileList list(temp.Write(_T("a.png"), Bytes(1, 0)), Helpers::FS_FileName, true, true);
	CString path = temp.Path(CString(_T('a'), 300) + _T(".png"));
	CHECK_FALSE(list.DeleteFile(path));
}

TEST_CASE("末尾の画像から離れた後に、元の画像へ戻れる") {
	for (int count = 1; count <= 3; count++) {
		CAPTURE(count);
		TempDir temp;
		CString last;
		for (int i = 0; i < count; i++) {
			CString name;
			name.Format(_T("%d.png"), i);
			last = temp.Write(name, Bytes(1, 0));
		}
		CFileList list(last, Helpers::FS_FileName, true, false);
		list.AwayFromCurrent();
		CHECK(list.GotoFile(last));
		REQUIRE(list.Current() != nullptr);
		CHECK(ToUtf8(list.Current()) == ToUtf8(last));
	}
}

TEST_CASE("一覧にないファイルへは移動しない") {
	TempDir temp;
	const CString path = temp.Write(_T("a.png"), Bytes(1, 0));
	CFileList list(path, Helpers::FS_FileName, true, true);
	CHECK_FALSE(list.GotoFile(temp.Path(_T("b.png"))));
	REQUIRE(list.Current() != nullptr);
	CHECK(ToUtf8(list.Current()) == ToUtf8(path));
}

TEST_CASE("別のフォルダーにある同じ名前のファイルを区別する") {
	TempDir first, second;
	const CString firstPath = first.Write(_T("a.png"), Bytes(1, 0));
	const CString secondPath = second.Write(_T("a.png"), Bytes(1, 0));
	const std::string paths = ToUtf8(firstPath) + "\r\n" + ToUtf8(secondPath) + "\r\n";
	const std::string content = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n" + paths;
	CFileList list(first.Write(_T("list.txt"), Bytes(content.begin(), content.end())), Helpers::FS_FileName, true, true);
	CHECK(list.GotoFile(secondPath));
	REQUIRE(list.Current() != nullptr);
	CHECK(ToUtf8(list.Current()) == ToUtf8(secondPath));
	CHECK(list.GotoFile(firstPath));
	REQUIRE(list.Current() != nullptr);
	CHECK(ToUtf8(list.Current()) == ToUtf8(firstPath));
}

TEST_CASE("同じファイルを複数回載せた一覧で、離れる前の位置へ戻れる") {
	TempDir temp;
	const CString a = temp.Write(_T("a.png"), Bytes(1, 0));
	const CString b = temp.Write(_T("b.png"), Bytes(1, 0));
	const CString c = temp.Write(_T("c.png"), Bytes(1, 0));
	const std::string paths = ToUtf8(a) + "\r\n" + ToUtf8(b) + "\r\n" + ToUtf8(a) + "\r\n" + ToUtf8(c) + "\r\n";
	const std::string content = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n" + paths;
	CFileList list(temp.Write(_T("list.txt"), Bytes(content.begin(), content.end())), Helpers::FS_FileName, true, true);
	list.Next();
	list.Next();
	REQUIRE(list.CurrentIndex() == 2);
	list.AwayFromCurrent();
	CHECK(list.GotoFile(a, 2));
	CHECK(list.CurrentIndex() == 2);
	CHECK(list.GotoFile(a, 1));
	CHECK(list.CurrentIndex() == 0);
	CHECK(list.GotoFile(a, 10));
	CHECK(list.CurrentIndex() == 0);
}

TEST_CASE("つながったフォルダーの一覧と、無関係の一覧を区別する") {
	TempDir temp;
	const CString a = temp.Write(_T("a.png"), Bytes(1, 0));
	const CString sub = temp.Path(_T("sub"));
	REQUIRE(::CreateDirectory(sub, NULL));
	const CString b = temp.Write(_T("sub\\b.png"), Bytes(1, 0));
	{
		CFileList list(a, Helpers::FS_FileName, true, true);
		CFileList other(a, Helpers::FS_FileName, true, true);
		list.SetNavigationMode(Helpers::NM_LoopSubDirectories);
		CFileList* subList = list.Next();
		CHECK(subList != &list);
		CHECK(list.IsInChain(&list));
		CHECK(list.IsInChain(subList));
		CHECK(subList->IsInChain(&list));
		CHECK(subList->IsInChain(subList));
		CHECK_FALSE(list.IsInChain(&other));
		CHECK_FALSE(subList->IsInChain(&other));
		CHECK_FALSE(list.IsInChain(nullptr));
		list.SetNavigationMode(Helpers::NM_LoopDirectory);
	}
	::DeleteFile(b);
	::RemoveDirectory(sub);
}
