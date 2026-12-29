#include "support.h"
#include <gdiplus.h>
#include <locale.h>

int wmain(int argc, wchar_t** argv) {
	// 同梱の DLL とデコーダは、ビルド済みの JPEGView の横から読み込む
	::SetDllDirectory(APP_BIN_DIR);
	::CoInitialize(NULL);
	_tsetlocale(LC_ALL, _T(""));
	_tsetlocale(LC_NUMERIC, _T("C"));
	Gdiplus::GdiplusStartupInput input;
	ULONG_PTR token;
	Gdiplus::GdiplusStartup(&token, &input, NULL);

	std::vector<std::string> arguments;
	std::vector<const char*> pointers;
	for (int i = 0; i < argc; i++) {
		arguments.push_back(ToUtf8(argv[i]));
	}
	for (const std::string& argument : arguments) {
		pointers.push_back(argument.c_str());
	}
	doctest::Context context((int)pointers.size(), pointers.data());
	int result = context.run();

	Gdiplus::GdiplusShutdown(token);
	::CoUninitialize();
	return result;
}
