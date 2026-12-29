#include "support.h"
#include "BasicProcessing.h"
#include "ProcessingThreadPool.h"
#include <stdexcept>

typedef std::vector<uint32> Pixels;

// 4 分割して塗った、不透明な 32bit の画像
static Pixels Quadrants(int width, int height) {
	Pixels pixels((size_t)width * height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const int* c = QUADRANT_COLORS[(y >= height / 2) * 2 + (x >= width / 2)];
			pixels[(size_t)y * width + x] = 0xff000000 | c[0] << 16 | c[1] << 8 | c[2];
		}
	}
	return pixels;
}

static int Difference(uint32 a, uint32 b) {
	int result = 0;
	for (int shift = 0; shift < 24; shift += 8) {
		result = max(result, abs((int)(a >> shift & 0xff) - (int)(b >> shift & 0xff)));
	}
	return result;
}

// 各区画の中央の色の比較
static void CheckCenters(const uint32* actual, int width, int height, int tolerance) {
	REQUIRE(actual != NULL);
	Pixels expected = Quadrants(width, height);
	for (int i = 0; i < 4; i++) {
		size_t index = (size_t)(height / 4 + (i / 2) * (height / 2)) * width + width / 4 + (i % 2) * (width / 2);
		CAPTURE(i);
		CHECK(Difference(actual[index], expected[index]) <= tolerance);
	}
}

TEST_CASE("拡大と縮小で、どの命令セットでも同じ絵になる") {
	CProcessingThreadPool::This().CreateThreadPoolThreads();
	struct { CSize Source, Target; } cases[] = {
		{ CSize(1600, 1200), CSize(641, 479) },
		{ CSize(1601, 1199), CSize(13, 7) },
		{ CSize(33, 17), CSize(1280, 960) },
	};
	for (const auto& c : cases) {
		CAPTURE(c.Target.cx);
		Pixels source = Quadrants(c.Source.cx, c.Source.cy);
		bool shrink = c.Target.cx < c.Source.cx;
		for (int simd : { -1, (int)CBasicProcessing::SSE, (int)CBasicProcessing::AVX2 }) {
			CAPTURE(simd);
			CBasicProcessing::SIMDArchitecture arch = (CBasicProcessing::SIMDArchitecture)simd;
			void* result;
			if (simd < 0) {
				result = shrink
					? CBasicProcessing::SampleDown_HQ(c.Target, CPoint(0, 0), c.Target, c.Source, source.data(), 4, 0.0, Filter_Downsampling_Best_Quality)
					: CBasicProcessing::SampleUp_HQ(c.Target, CPoint(0, 0), c.Target, c.Source, source.data(), 4);
			} else {
				result = shrink
					? CBasicProcessing::SampleDown_HQ_SIMD(c.Target, CPoint(0, 0), c.Target, c.Source, source.data(), 4, 0.0, Filter_Downsampling_Best_Quality, arch)
					: CBasicProcessing::SampleUp_HQ_SIMD(c.Target, CPoint(0, 0), c.Target, c.Source, source.data(), 4, arch);
			}
			CheckCenters((const uint32*)result, c.Target.cx, c.Target.cy, 3);
			delete[] (uint32*)result;
		}
	}
	CProcessingThreadPool::This().StopAllThreads();
}

TEST_CASE("90 度ずつ 4 回の回転と、2 回の左右反転で元に戻る") {
	const int width = 101, height = 67;
	Pixels original = Quadrants(width, height);
	Pixels pixels = original;
	int w = width, h = height;
	for (int i = 0; i < 4; i++) {
		uint32* rotated = (uint32*)CBasicProcessing::Rotate32bpp(w, h, pixels.data(), 90);
		REQUIRE(rotated != NULL);
		pixels.assign(rotated, rotated + pixels.size());
		delete[] rotated;
		std::swap(w, h);
	}
	CHECK(pixels == original);

	for (int i = 0; i < 2; i++) {
		uint32* mirrored = (uint32*)CBasicProcessing::Mirror32bpp(width, height, pixels.data(), true);
		REQUIRE(mirrored != NULL);
		pixels.assign(mirrored, mirrored + pixels.size());
		delete[] mirrored;
	}
	CHECK(pixels == original);
}

TEST_CASE("切り抜きは指定した範囲だけを写す") {
	Pixels original = Quadrants(100, 80);
	uint32* cropped = (uint32*)CBasicProcessing::Crop32bpp(100, 80, original.data(), CRect(50, 40, 60, 45));
	REQUIRE(cropped != NULL);
	for (int i = 0; i < 10 * 5; i++) {
		CHECK(cropped[i] == original[40 * 100 + 50]);
	}
	delete[] cropped;
}

// 帯の処理で必ず例外を投げる要求
class CThrowingRequest : public CProcessingRequest {
public:
	CThrowingRequest(CSize size) : CProcessingRequest(NULL, size, NULL, size, CPoint(0, 0), size) {}
	virtual bool ProcessStrip(int offsetY, int sizeY) { throw std::runtime_error("strip"); }
};

TEST_CASE("帯の処理が例外を投げても、外へ出さずに失敗を返す") {
	CProcessingThreadPool::This().CreateThreadPoolThreads();
	for (int size : { 10, 1000 }) {
		CAPTURE(size);
		CThrowingRequest request(CSize(size, size));
		bool result = true;
		CHECK_NOTHROW(result = CProcessingThreadPool::This().Process(&request));
		CHECK_FALSE(result);
	}
	CProcessingThreadPool::This().StopAllThreads();
}
