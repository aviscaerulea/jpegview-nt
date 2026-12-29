#include "support.h"
#include "Helpers.h"

const int QUADRANT_COLORS[4][3] = { { 200, 30, 30 }, { 30, 160, 60 }, { 30, 60, 200 }, { 230, 210, 40 } };

static const DWORD LOAD_TIMEOUT_MS = 30000;

std::string ToUtf8(LPCTSTR text) {
	return CW2A(text, CP_UTF8).operator LPSTR();
}

CString FixturePath(LPCTSTR name) {
	TCHAR fullPath[MAX_PATH];
	::GetFullPathName(CString(FIXTURE_DIR) + name, MAX_PATH, fullPath, NULL);
	return fullPath;
}

Bytes ReadBytes(LPCTSTR path) {
	FILE* file = _tfopen(path, _T("rb"));
	REQUIRE(file != NULL);
	Bytes data((size_t)Helpers::GetFileSize(path));
	size_t read = fread(data.data(), 1, data.size(), file);
	fclose(file);
	REQUIRE(read == data.size());
	return data;
}

TempDir::TempDir() {
	TCHAR base[MAX_PATH], path[MAX_PATH];
	::GetTempPath(MAX_PATH, base);
	REQUIRE(::GetTempFileName(base, _T("jpv"), 0, path) != 0);
	::DeleteFile(path);
	REQUIRE(::CreateDirectory(path, NULL));
	m_path = path;
}

TempDir::~TempDir() {
	CFindFile find;
	for (BOOL found = find.FindFile(m_path + _T("\\*")); found; found = find.FindNextFile()) {
		if (!find.IsDots()) {
			::DeleteFile(find.GetFilePath());
		}
	}
	find.Close();
	::RemoveDirectory(m_path);
}

CString TempDir::Path(LPCTSTR name) const {
	return m_path + _T("\\") + name;
}

CString TempDir::Write(LPCTSTR name, const Bytes& data) const {
	CString path = Path(name);
	FILE* file = _tfopen(path, _T("wb"));
	REQUIRE(file != NULL);
	fwrite(data.data(), 1, data.size(), file);
	fclose(file);
	return path;
}

LoadResult Loader::Load(LPCTSTR path, int frame) {
	CImageProcessingParams processing(0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
	CProcessParams params(640, 480, CSize(1920, 1080), CRotationParams(0), 0, -1.0,
		Helpers::ZM_FitToScreenNoZoom, CPoint(0, 0), processing, PFLAG_HighQualityResampling);
	HANDLE finished = ::CreateEvent(NULL, TRUE, FALSE, NULL);
	int handle = m_thread.AsyncLoad(path, frame, params, NULL, finished);
	if (::WaitForSingleObject(finished, LOAD_TIMEOUT_MS) != WAIT_OBJECT_0) {
		_ftprintf(stderr, _T("load timed out: %s\n"), path);
		fflush(stderr);
		::TerminateProcess(::GetCurrentProcess(), 3);
	}
	::CloseHandle(finished);
	CImageData data = m_thread.GetLoadedImage(handle);
	return { std::unique_ptr<CJPEGImage>(data.Image), data.IsRequestFailedOutOfMemory, data.IsRequestFailedException };
}

void CheckQuadrants(CJPEGImage& image, int shift, double scale, int tolerance) {
	int width = image.OrigWidth(), height = image.OrigHeight();
	int channels = image.OriginalChannels();
	int stride = Helpers::DoPadding(width * channels, 4);
	const unsigned char* pixels = (const unsigned char*)image.OriginalPixels();
	REQUIRE(pixels != NULL);
	for (int i = 0; i < 4; i++) {
		int x = width / 4 + (i % 2) * (width / 2);
		int y = height / 4 + (i / 2) * (height / 2);
		const unsigned char* bgr = pixels + (size_t)y * stride + x * channels;
		const int* expected = QUADRANT_COLORS[(i + shift) % 4];
		double difference = 0;
		for (int c = 0; c < 3; c++) {
			difference = max(difference, fabs(bgr[2 - c] - expected[c] * scale));
		}
		CAPTURE(i);
		CHECK(difference <= tolerance);
	}
}
