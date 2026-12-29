// Exported methods of the WICLoader DLL

#include "stdafx.h"
#include "MaxImageDef.h"
#include <new>

#pragma comment(lib, "WindowsCodecs.lib")


#define IFS(fn)                \
{                              \
	if (SUCCEEDED(hr)) {       \
		hr = (fn);             \
	}                          \
}

#define RELEASE_INTERFACE(pi)  \
{                              \
	if (pi) {                  \
		pi->Release();         \
		pi = NULL;             \
	}                          \
}


// forward declarations
static IStream* CopyFileToStream(LPCWSTR fileName);
static HRESULT CopyWICBitmapToBuffer(IWICBitmapSource *piBitmapSource, byte* pBuffer);

typedef byte* Allocator(int sizeInBytes);
typedef void Deallocator(byte* buffer);

// Checks if WIC is installed by asking for the WIC imaging factory.
// WIC is integral part of Windows Vista and Windows 7 and can be installed for XP
__declspec(dllexport) bool __stdcall WICPresent(void) {
	bool wicPresent = false;
	IWICImagingFactory *piImagingFactory = NULL;
	HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (LPVOID*) &piImagingFactory);
	if (SUCCEEDED(hr)) {
		wicPresent = true;
	}
	RELEASE_INTERFACE(piImagingFactory);

	return wicPresent;
}

// Loads the given image file with WIC. Returns NULL if loading fails. Memory is allocated and deallocated by the
// given function pointers to decouple from CRT version
__declspec(dllexport) byte* __stdcall LoadImageWithWIC(LPCWSTR fileName, Allocator* allocator, Deallocator* deallocator,
	unsigned int* width, unsigned int* height) {

	// The JPEG XR decoder of Windows never releases its stream if a corrupt file has no frame.
	// A decoder created from the file name would keep the file open until the process ends, so it reads
	// from a copy in memory, which is emptied at the end in this case.
	IStream *piStream = CopyFileToStream(fileName);
	if (piStream == NULL) {
		return NULL;
	}

	IWICImagingFactory *piImagingFactory = NULL;
	IWICBitmapDecoder *piDecoder = NULL;
	IWICBitmapFrameDecode *piBitmapFrame = NULL;
	UINT frameCount = 0;
	HRESULT hr = S_OK;

	IFS(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (LPVOID*) &piImagingFactory));
	IFS(piImagingFactory->CreateDecoderFromStream(piStream, NULL, WICDecodeMetadataCacheOnDemand, &piDecoder));
	IFS(piDecoder->GetFrameCount(&frameCount));

	byte* bitmapBuffer = NULL;

	if (frameCount > 0) {
		IFS(piDecoder->GetFrame(0, &piBitmapFrame));
		if (SUCCEEDED(hr)) {
			piBitmapFrame->GetSize(width, height);
			if (*width <= MAX_IMAGE_DIMENSION && *height <= MAX_IMAGE_DIMENSION) {
				if ((double)*width * *height <= MAX_IMAGE_PIXELS) {
					bitmapBuffer = allocator(*width * *height * 4);
					if (bitmapBuffer != NULL) {
						hr = CopyWICBitmapToBuffer(piBitmapFrame, bitmapBuffer);
						if (!SUCCEEDED(hr)) {
							deallocator(bitmapBuffer);
							bitmapBuffer = NULL;
						}
					}
				}
			}
			piBitmapFrame->Release();
			piBitmapFrame = NULL;
		}
	}

	RELEASE_INTERFACE(piDecoder);
	RELEASE_INTERFACE(piImagingFactory);
	if (frameCount == 0) {
		const ULARGE_INTEGER empty = { 0 };
		piStream->SetSize(empty);
	}
	RELEASE_INTERFACE(piStream);

	return bitmapBuffer;
}

// Creates a memory stream with a copy of the file. Returns NULL if the file cannot be read or is too large
static IStream* CopyFileToStream(LPCWSTR fileName) {
	HANDLE file = CreateFileW(fileName, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
	if (file == INVALID_HANDLE_VALUE) {
		return NULL;
	}

	IStream *piStream = NULL;
	LARGE_INTEGER size;
	if (GetFileSizeEx(file, &size) && size.QuadPart <= MAX_WIC_FILE_SIZE) {
		byte* buffer = new(std::nothrow) byte[(size_t)size.QuadPart];
		DWORD read = 0;
		if (buffer != NULL && ReadFile(file, buffer, (DWORD)size.QuadPart, &read, NULL) && read == size.QuadPart) {
			ULONG written = 0;
			const LARGE_INTEGER start = { 0 };
			if (SUCCEEDED(CreateStreamOnHGlobal(NULL, TRUE, &piStream)) &&
				(FAILED(piStream->Write(buffer, read, &written)) || written != read ||
				FAILED(piStream->Seek(start, STREAM_SEEK_SET, NULL)))) {
				RELEASE_INTERFACE(piStream);
			}
		}
		delete[] buffer;
	}
	CloseHandle(file);

	return piStream;
}

static HRESULT CopyWICBitmapToBuffer(IWICBitmapSource *piBitmapSource, byte* targetBuffer) {
	HRESULT hr = S_OK;
	UINT width = 0;
	UINT height = 0;
	IWICImagingFactory *piImagingFactory = NULL;
	IWICFormatConverter *piFormatConverter = NULL;

	IFS(CoCreateInstance(CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, IID_IWICImagingFactory, (LPVOID*) &piImagingFactory));
	IFS(piImagingFactory->CreateFormatConverter(&piFormatConverter));
	IFS(piFormatConverter->Initialize(piBitmapSource, GUID_WICPixelFormat32bppBGR, WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom));
	IFS(piFormatConverter->GetSize(&width, &height));

	if (SUCCEEDED(hr)) {
		UINT stride = width * 4;
		WICRect rc = { 0, 0, (int)width, (int)height };
		IFS(piFormatConverter->CopyPixels(&rc, stride, stride * height, targetBuffer));
	}

	RELEASE_INTERFACE(piFormatConverter);
	RELEASE_INTERFACE(piImagingFactory);

	return hr;
}


 
