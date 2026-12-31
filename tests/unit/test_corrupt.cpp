#include "support.h"
#include "TJPEGWrapper.h"
#include "libjpeg-turbo\include\turbojpeg.h"
#include <psapi.h>
#include <random>
#include <stdlib.h>

#pragma comment(lib, "psapi.lib")

static std::vector<CString> FixtureNames() {
	std::vector<CString> names;
	CFindFile find;
	for (BOOL found = find.FindFile(FixturePath(_T("*"))); found; found = find.FindNextFile()) {
		if (!find.IsDirectory() && find.GetFileName().Right(3) != _T(".py")) {
			names.push_back(find.GetFileName());
		}
	}
	return names;
}

static int MutationCount() {
	const char* value = getenv("JPEGVIEW_TEST_MUTATIONS");
	return value == NULL ? 8 : atoi(value);
}

static Bytes Mutate(const Bytes& original, std::mt19937& random) {
	Bytes data = original;
	size_t range = random() % 2 == 0 ? min(data.size(), (size_t)512) : data.size();
	for (int n = 1 + random() % 8; n > 0; n--) {
		static const unsigned char INTERESTING[] = { 0x00, 0x01, 0x7f, 0x80, 0xff };
		data[random() % range] = random() % 2 == 0 ? INTERESTING[random() % 5] : (unsigned char)random();
	}
	if (random() % 4 == 0) {
		data.resize(1 + random() % data.size());
	}
	return data;
}

static Bytes BreakFirstChunk(const Bytes& png) {
	Bytes broken = png;
	broken[8 + 8] = 0xff;
	return broken;
}

TEST_CASE("ヘッダーの壊れた PNG の後も、別のスレッドが PNG を読める") {
	TempDir temp;
	CString broken = temp.Write(_T("broken.png"), BreakFirstChunk(ReadBytes(FixturePath(_T("rgb.png")))));
	Loader first, second;
	first.Load(broken);
	LoadResult result = second.Load(FixturePath(_T("rgb.png")));
	REQUIRE(result.Image);
	CheckQuadrants(*result.Image, 0, 1.0, 0);
}

TEST_CASE("途中で切れた WebP の静止画を、不定な画素で表示しない") {
	TempDir temp;
	Loader loader;
	Bytes data = ReadBytes(FixturePath(_T("lossy.webp")));
	data.resize(data.size() / 2);
	CHECK_FALSE(loader.Load(temp.Write(_T("cut.webp"), data)).Image);
}

TEST_CASE("寸法に対してデータの足りない TGA を、短時間で読み終える") {
	TempDir temp;
	Loader loader;
	for (unsigned char type : { 2, 10 }) {
		CAPTURE((int)type);
		Bytes tga = { 0, 0, type, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff, 0xe8, 0x03, 16, 0x20, 0, 0 };
		loader.Load(temp.Write(_T("short.tga"), tga));
	}
}

TEST_CASE("フレームのない壊れた JPEG XR を読んだ後に、そのファイルを消せる") {
	TempDir temp;
	Loader loader;
	Bytes jxr = ReadBytes(FixturePath(_T("lossless.jxr")));
	// 画像データの長さを表す項目の型を、存在しない型にする
	jxr[108] = 0x0d;
	CString path = temp.Write(_T("broken.jxr"), jxr);
	CHECK_FALSE(loader.Load(path).Image);
	loader.Release(path);
	CHECK_UNARY(::DeleteFile(path));
}

TEST_CASE("空のファイルと 1 バイトのファイルを読んでも異常終了しない") {
	TempDir temp;
	Loader loader;
	for (const CString& name : FixtureNames()) {
		CAPTURE(ToUtf8(name));
		CHECK_FALSE(loader.Load(temp.Write(name, Bytes())).Image);
		CHECK_FALSE(loader.Load(temp.Write(name, Bytes(1, 0xff))).Image);
	}
}

TEST_CASE("壊れた画像を読んでも異常終了せず、続けて正常な画像を読める") {
	TempDir temp;
	Loader loader;
	int count = MutationCount();
	const char* seed = getenv("JPEGVIEW_TEST_SEED");
	for (const CString& name : FixtureNames()) {
		CAPTURE(ToUtf8(name));
		Bytes original = ReadBytes(FixturePath(name));
		std::mt19937 random(seed == NULL ? 1 : atoi(seed));
		for (int n = 0; n < count; n++) {
			CString path = temp.Write(name, Mutate(original, random));
			loader.Load(path, n % 3);
			loader.Release(path);
		}
		LoadResult result = loader.Load(FixturePath(name));
		CHECK_UNARY(result.Image != nullptr);
	}
}

// ビッグエンディアンの整数の追加
static void PutBig(Bytes& data, unsigned int value, int size) {
	for (int i = size - 1; i >= 0; i--) {
		data.push_back((unsigned char)(value >> (8 * i)));
	}
}

// PSD の画像リソースのブロック。length はブロックに書く長さで、奇数の長さのデータは 1 バイト詰める
static Bytes ResourceBlock(unsigned short id, unsigned int length, const Bytes& data = Bytes()) {
	Bytes block = { '8', 'B', 'I', 'M' };
	PutBig(block, id, 2);
	PutBig(block, 0, 2);
	PutBig(block, length, 4);
	block.insert(block.end(), data.begin(), data.end());
	if (data.size() % 2 != 0) {
		block.push_back(0);
	}
	return block;
}

// rle.psd の画像リソースの先頭へのブロックの挿入。オフセット 30 の 4 バイトがリソース全体の長さ
static Bytes InsertResources(const Bytes& blocks) {
	Bytes psd = ReadBytes(FixturePath(_T("rle.psd")));
	unsigned int size = psd[30] << 24 | psd[31] << 16 | psd[32] << 8 | psd[33];
	Bytes length;
	PutBig(length, size + (unsigned int)blocks.size(), 4);
	std::copy(length.begin(), length.end(), psd.begin() + 30);
	psd.insert(psd.begin() + 34, blocks.begin(), blocks.end());
	return psd;
}

TEST_CASE("リソース長の壊れた PSD を、短時間で読み終える") {
	TempDir temp;
	Loader loader;
	// 長さを符号付きの移動量とみなすと、同じブロックの先頭へ戻る
	Bytes psd = InsertResources(ResourceBlock(0x03ed, 0xfffffff4));
	LoadResult result = loader.Load(temp.Write(_T("length.psd"), psd));
	REQUIRE(result.Image);
	CheckQuadrants(*result.Image, 0, 1.0, 0);
	// 深度を 16 にすると、埋め込みサムネイルを探す経路に入る
	psd[23] = 16;
	CHECK_FALSE(loader.Load(temp.Write(_T("thumb.psd"), psd)).Image);
}

TEST_CASE("行バイト数の表が 32 ビットを超える PSB は、読まない") {
	TempDir temp;
	Loader loader;
	// 表の大きさは 32768 × 32768 × 4 で、32 ビットでは 0 になる
	Bytes psb = GrayPsd(2, 32768, 32768, 64, 1, Bytes(128 * 1024, 0));
	CHECK_FALSE(loader.Load(temp.Write(_T("table.psb"), psb)).Image);
}

// このプロセスが確保しているメモリの量
static size_t PrivateUsage() {
	PROCESS_MEMORY_COUNTERS_EX counters = {};
	REQUIRE(::GetProcessMemoryInfo(::GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&counters, sizeof(counters)));
	return counters.PrivateUsage;
}

TEST_CASE("ICC プロファイルを複数持つ PSD を読み返しても、メモリが増え続けない") {
	const unsigned int size = 16 * 1024 * 1024;
	Bytes block = ResourceBlock(0x040f, size, Bytes(size, 0));
	Bytes blocks = block;
	blocks.insert(blocks.end(), block.begin(), block.end());
	TempDir temp;
	Loader loader;
	CString path = temp.Write(_T("icc.psd"), InsertResources(blocks));
	CHECK_UNARY(loader.Load(path).Image != nullptr);
	size_t before = PrivateUsage();
	for (int i = 1; i < 8; i++) {
		CHECK_UNARY(loader.Load(path).Image != nullptr);
	}
	CHECK(PrivateUsage() < before + 64 * 1024 * 1024);
}

TEST_CASE("サムネイルを複数持つ PSD を読み返しても、メモリが増え続けない") {
	// サムネイルのブロックは、28 バイトのヘッダーの後に JPEG が続く
	Bytes data(28, 0);
	Bytes jpeg = ReadBytes(FixturePath(_T("baseline.jpg")));
	data.insert(data.end(), jpeg.begin(), jpeg.end());
	Bytes blocks;
	for (int i = 0; i < 1000; i++) {
		Bytes block = ResourceBlock(i % 2 == 0 ? 0x0409 : 0x040c, (unsigned int)data.size(), data);
		blocks.insert(blocks.end(), block.begin(), block.end());
	}
	Bytes psd = InsertResources(blocks);
	// 深度を 16 にすると、埋め込みサムネイルを表示する
	psd[23] = 16;
	TempDir temp;
	Loader loader;
	CString path = temp.Write(_T("thumbs.psd"), psd);
	size_t before = 0;
	for (int i = 0; i < 3; i++) {
		LoadResult result = loader.Load(path);
		REQUIRE(result.Image);
		CheckQuadrants(*result.Image);
		result.Image.reset();
		if (i == 0) {
			before = PrivateUsage();
		}
	}
	CHECK(PrivateUsage() < before + 32 * 1024 * 1024);
}

TEST_CASE("フレームのない壊れた JPEG XR を読み返しても、メモリが増え続けない") {
	const size_t padding = 20 * 1024 * 1024;
	Bytes jxr = ReadBytes(FixturePath(_T("lossless.jxr")));
	// 画像データの長さを表す項目の型を、存在しない型にする
	jxr[108] = 0x0d;
	jxr.resize(jxr.size() + padding);
	TempDir temp;
	Loader loader;
	CString path = temp.Write(_T("broken.jxr"), jxr);
	CHECK_FALSE(loader.Load(path).Image);
	size_t before = PrivateUsage();
	for (int i = 0; i < 4; i++) {
		CHECK_FALSE(loader.Load(path).Image);
	}
	CHECK(PrivateUsage() < before + padding);
}

// バイト列の末尾への追加
static void Append(Bytes& data, std::initializer_list<unsigned char> bytes) {
	data.insert(data.end(), bytes);
}

// 同じ内容のスキャンを scans 個並べた、16x16 のグレースケールのプログレッシブ JPEG
static Bytes ProgressiveJpeg(int scans) {
	Bytes jpeg = { 0xff, 0xd8, 0xff, 0xdb, 0x00, 0x43, 0x00 };
	jpeg.insert(jpeg.end(), 64, 1);
	Append(jpeg, { 0xff, 0xc2, 0x00, 0x0b, 8, 0, 16, 0, 16, 1, 1, 0x11, 0 });
	Append(jpeg, { 0xff, 0xc4, 0x00, 0x14, 0x00, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 });
	for (int i = 0; i < scans; i++) {
		Append(jpeg, { 0xff, 0xda, 0x00, 0x08, 1, 1, 0x00, 0, 0, 0x00, 0x0f });
	}
	Append(jpeg, { 0xff, 0xd9 });
	return jpeg;
}

TEST_CASE("スキャンが 500 個までの JPEG は読み、超える JPEG は読まない") {
	TempDir temp;
	Loader loader;
	CHECK_UNARY(loader.Load(temp.Write(_T("500.jpg"), ProgressiveJpeg(500))).Image != nullptr);
	CHECK_FALSE(loader.Load(temp.Write(_T("501.jpg"), ProgressiveJpeg(501))).Image);
}

TEST_CASE("RAW や PSD に埋め込まれた JPEG も、スキャンが 500 個を超えると読まない") {
	auto reads = [](int scans) {
		Bytes jpeg = ProgressiveJpeg(scans);
		int width, height, channels;
		TJSAMP subsampling;
		bool outOfMemory;
		std::unique_ptr<unsigned char[]> pixels((unsigned char*)TurboJpeg::ReadImage(
			width, height, channels, subsampling, outOfMemory, jpeg.data(), (int)jpeg.size()));
		return pixels != nullptr;
	};
	CHECK(reads(500));
	CHECK_FALSE(reads(501));
}

TEST_CASE("スキャンの開始に見えるバイト列が画像の外に多くある JPEG も読める") {
	Bytes marks;
	for (int i = 0; i < 1000; i++) {
		Append(marks, { 0xff, 0xda });
	}
	Bytes jpeg = ReadBytes(FixturePath(_T("baseline.jpg")));
	Bytes comment = { 0xff, 0xfe, (unsigned char)((marks.size() + 2) >> 8), (unsigned char)(marks.size() + 2) };
	comment.insert(comment.end(), marks.begin(), marks.end());

	Bytes inComment = jpeg;
	inComment.insert(inComment.begin() + 2, comment.begin(), comment.end());
	Bytes afterEnd = jpeg;
	afterEnd.insert(afterEnd.end(), marks.begin(), marks.end());

	TempDir temp;
	Loader loader;
	CHECK_UNARY(loader.Load(temp.Write(_T("comment.jpg"), inComment)).Image != nullptr);
	CHECK_UNARY(loader.Load(temp.Write(_T("after.jpg"), afterEnd)).Image != nullptr);
}

// 本文を svg 要素で囲んだ SVG
static Bytes Svg(const std::string& body, const std::string& prolog = "") {
	std::string svg = prolog + "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"16\">" + body + "</svg>";
	return Bytes(svg.begin(), svg.end());
}

static std::string Repeat(const std::string& text, int count) {
	std::string result;
	for (int i = 0; i < count; i++) {
		result += text;
	}
	return result;
}

TEST_CASE("要素を深く入れ子にした SVG は、読まない") {
	const std::string deep = Repeat("<g>", 100000) + Repeat("</g>", 100000);
	struct { LPCTSTR Name; Bytes Data; } cases[] = {
		{ _T("deep.svg"), Svg(deep) },
		{ _T("comment-open.svg"), Svg("<!-->" + Repeat("</g>", 100000) + "-->" + deep) },
		{ _T("comment-dash.svg"), Svg("<!--->" + Repeat("</g>", 100000) + "-->" + deep) },
		{ _T("doctype-bracket.svg"), Svg(deep, "<!DOCTYPE svg ]>") },
		{ _T("doctype-brackets.svg"), Svg(deep, "<!DOCTYPE svg []]>") },
	};
	TempDir temp;
	Loader loader;
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		CHECK_FALSE(loader.Load(temp.Write(c.Name, c.Data)).Image);
	}
}

TEST_CASE("入れ子の浅い SVG は、要素の数や要素に見える文字列によらず読める") {
	const std::string tags = Repeat("<g>", 1000);
	struct { LPCTSTR Name; Bytes Data; } cases[] = {
		{ _T("nested.svg"), Svg(Repeat("<g>", 200) + Repeat("</g>", 200)) },
		{ _T("siblings.svg"), Svg(Repeat("<g></g>", 1000)) },
		{ _T("comment.svg"), Svg("<!--" + tags + "-->") },
		{ _T("cdata.svg"), Svg("<style><![CDATA[" + tags + "]]></style>") },
		{ _T("doctype.svg"), Svg("", "<!DOCTYPE svg [ <!-- " + tags + " --> ]>") },
		{ _T("attribute.svg"), Svg("<g id=\"" + tags + "\"></g>") },
	};
	TempDir temp;
	Loader loader;
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		CHECK_UNARY(loader.Load(temp.Write(c.Name, c.Data)).Image != nullptr);
	}
}
