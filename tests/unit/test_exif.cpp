#include "support.h"
#include "EXIFReader.h"
#include "Helpers.h"
#include "SaveImage.h"

static void Append(Bytes& data, unsigned int value, int size) {
	for (int i = 0; i < size; i++) {
		data.push_back((unsigned char)(value >> (8 * i)));
	}
}

struct Tag {
	unsigned int Id, Type, Count, Value;
};

static const unsigned int IFD0_OFFSET = 8;

static unsigned int IfdSize(size_t tags) {
	return (unsigned int)(2 + 12 * tags + 4);
}

static void AppendIfd(Bytes& data, const std::vector<Tag>& tags, unsigned int nextIfd) {
	Append(data, (unsigned int)tags.size(), 2);
	for (const Tag& tag : tags) {
		Append(data, tag.Id, 2);
		Append(data, tag.Type, 2);
		Append(data, tag.Count, 4);
		Append(data, tag.Value, 4);
	}
	Append(data, nextIfd, 4);
}

// APP1 ブロックの長さの書き込み
static void SetBlockSize(Bytes& block, size_t size) {
	block[2] = (unsigned char)((size - 2) >> 8);
	block[3] = (unsigned char)(size - 2);
}

// リトルエンディアンの TIFF ヘッダーと IFD0 を持つ APP1 ブロック
static Bytes ExifBlock(const std::vector<Tag>& ifd0, const Bytes& rest = Bytes(), unsigned int nextIfd = 0) {
	Bytes block = { 0xff, 0xe1, 0, 0, 'E', 'x', 'i', 'f', 0, 0, 'I', 'I', 42, 0, IFD0_OFFSET, 0, 0, 0 };
	AppendIfd(block, ifd0, nextIfd);
	block.insert(block.end(), rest.begin(), rest.end());
	SetBlockSize(block, block.size());
	return block;
}

// ブロックの外側に続くデータ。ここを読んだことが値から分かる
static size_t AppendOutside(Bytes& block) {
	size_t offset = block.size() - 10;
	for (int i = 0; i < 16; i++) {
		block.insert(block.end(), { 'L', 'E', 'A', 'K' });
	}
	block.push_back(0);
	return offset;
}

TEST_CASE("EXIF の向きだけを持つブロックが末尾まで埋まっていても、向きを読む") {
	Bytes block = ExifBlock({ { 0x112, 3, 1, 6 } });
	CEXIFReader reader(block.data(), IF_JPEG);
	CHECK(reader.GetImageOrientation() == 6);
}

TEST_CASE("EXIF の機種名、露出、撮影日時を読む") {
	Bytes rest;
	unsigned int restOffset = IFD0_OFFSET + IfdSize(2);
	const char model[] = "Test Camera";
	rest.assign(model, model + sizeof(model));
	unsigned int exifOffset = restOffset + (unsigned int)rest.size();
	unsigned int valuesOffset = exifOffset + IfdSize(2);
	AppendIfd(rest, { { 0x829A, 5, 1, valuesOffset }, { 0x9003, 2, 20, valuesOffset + 8 } }, 0);
	Append(rest, 10, 4);
	Append(rest, 2500, 4);
	const char date[] = "2026:11:22 09:59:01";
	rest.insert(rest.end(), date, date + sizeof(date));
	Bytes block = ExifBlock({ { 0x110, 2, sizeof(model), restOffset }, { 0x8769, 4, 1, exifOffset } }, rest);

	CEXIFReader reader(block.data(), IF_JPEG);
	CHECK(ToUtf8(reader.GetCameraModel()) == "Test Camera");
	CHECK(reader.GetExposureTime().Numerator == 1);
	CHECK(reader.GetExposureTime().Denominator == 250);
	REQUIRE(reader.GetAcquisitionTimePresent());
	CHECK(reader.GetAcquisitionTime().wYear == 2026);
	CHECK(reader.GetAcquisitionTime().wSecond == 1);
}

TEST_CASE("EXIF の値がブロックの外を指していても、外側のメモリを読まない") {
	SUBCASE("機種名") {
		Bytes block = ExifBlock({ { 0x110, 2, 32, 0 } });
		unsigned int outside = (unsigned int)AppendOutside(block);
		*(unsigned int*)&block[10 + IFD0_OFFSET + 2 + 8] = outside;
		CEXIFReader reader(block.data(), IF_JPEG);
		CHECK_FALSE(reader.GetCameraModelPresent());
	}
	SUBCASE("終端のない機種名") {
		Bytes block = ExifBlock({ { 0x110, 2, 32, IFD0_OFFSET + IfdSize(1) } }, { 'A', 'B', 'C', 'D', 'E' });
		AppendOutside(block);
		CEXIFReader reader(block.data(), IF_JPEG);
		CHECK(ToUtf8(reader.GetCameraModel()).find("LEAK") == std::string::npos);
	}
	SUBCASE("露出時間") {
		Bytes rest;
		unsigned int exifOffset = IFD0_OFFSET + IfdSize(1);
		AppendIfd(rest, { { 0x829A, 5, 1, exifOffset + IfdSize(1) } }, 0);
		Bytes block = ExifBlock({ { 0x8769, 4, 1, exifOffset } }, rest);
		AppendOutside(block);
		CEXIFReader reader(block.data(), IF_JPEG);
		CHECK_FALSE(reader.GetExposureTimePresent());
	}
}

TEST_CASE("EXIF のサムネイルを消すと、IFD1 への参照が 0 になる") {
	Bytes block = ExifBlock({ { 0x112, 3, 1, 1 } }, Bytes(400, 0), 0x0123);
	CEXIFReader reader(block.data(), IF_JPEG);
	reader.DeleteThumbnail();
	CHECK(*(unsigned int*)&block[10 + IFD0_OFFSET + 2 + 12] == 0);
}

TEST_CASE("JPEG のマーカーを、ストリームの範囲内だけで探す") {
	Bytes jpeg = { 0xff, 0xd8, 0xff, 0xe0, 0, 4, 0, 0, 0xff, 0xfe, 0, 6, 't', 'e', 's', 't' };
	CHECK(Helpers::FindJPEGMarker(jpeg.data(), (int)jpeg.size(), 0xfe) == &jpeg[8]);

	SUBCASE("ブロックの長さがストリームの外を指す") {
		jpeg[5] = 14;
		jpeg.insert(jpeg.end(), { 0xff, 0xfe, 0, 6 });
		CHECK(Helpers::FindJPEGMarker(jpeg.data(), 16, 0xfe) == nullptr);
	}
	SUBCASE("ストリームが 0xFF で終わる") {
		Bytes cut = { 0xff, 0xd8, 0xff, 0xff, 0xfe };
		CHECK(Helpers::FindJPEGMarker(cut.data(), 4, 0xfe) == nullptr);
	}
}

TEST_CASE("ストリームの途中で切れた JPEG のコメントと EXIF を読まない") {
	Bytes jpeg = { 0xff, 0xd8, 0xff, 0xfe, 0, 40, 't', 'e', 's', 't', ' ', 't', 'e', 's', 't' };
	size_t size = jpeg.size();
	AppendOutside(jpeg);
	CHECK(Helpers::GetJPEGComment(jpeg.data(), (int)size).IsEmpty());

	Bytes exif = { 0xff, 0xd8, 0xff, 0xe1, 0x10, 0, 'E', 'x', 'i', 'f', 0, 0, 'I', 'I' };
	CHECK(Helpers::FindEXIFBlock(exif.data(), (int)exif.size()) == nullptr);
}

TEST_CASE("不正な撮影日時は、空の文字列にする") {
	SYSTEMTIME valid = { 2026, 11, 0, 22, 9, 59, 1, 0 };
	CHECK_FALSE(Helpers::SystemTimeToString(valid).Trim().IsEmpty());
	SYSTEMTIME invalid = { 2020, 0, 0, 0, 25, 61, 61, 0 };
	CString text = Helpers::SystemTimeToString(invalid);
	CHECK(ToUtf8(text.Trim()) == "");
}

TEST_CASE("終端のない JPEG コメントの外側を読まない") {
	// 英字が 8 割を超え、UTF-8 として不正な本文
	const std::string body = "Sample camera comment \xE9 text";
	Bytes jpeg = { 0xff, 0xd8, 0xff, 0xfe, 0, (unsigned char)(body.size() + 2) };
	jpeg.insert(jpeg.end(), body.begin(), body.end());
	size_t size = jpeg.size();
	const char outside[] = "Intel(R) JPEG Library";
	jpeg.insert(jpeg.end(), outside, outside + sizeof(outside));
	CHECK_FALSE(Helpers::GetJPEGComment(jpeg.data(), (int)size).IsEmpty());
}

TEST_CASE("BOM の付いた UNICODE の EXIF ユーザーコメントを、BOM を除いて読む") {
	const std::wstring text = L"テスト comment";
	for (bool bigEndian : { true, false }) {
		CAPTURE(bigEndian);
		const char code[] = "UNICODE";
		Bytes value(code, code + sizeof(code));
		std::wstring marked = L'\xFEFF' + text;
		for (wchar_t c : marked) {
			value.push_back((unsigned char)(bigEndian ? c >> 8 : c));
			value.push_back((unsigned char)(bigEndian ? c : c >> 8));
		}
		unsigned int exifOffset = IFD0_OFFSET + IfdSize(1);
		Bytes rest;
		AppendIfd(rest, { { 0x9286, 7, (unsigned int)value.size(), exifOffset + IfdSize(1) } }, 0);
		rest.insert(rest.end(), value.begin(), value.end());
		Bytes block = ExifBlock({ { 0x8769, 4, 1, exifOffset } }, rest);
		CEXIFReader reader(block.data(), IF_JPEG);
		CHECK(ToUtf8(reader.GetUserComment()) == ToUtf8(text.c_str()));
	}
}

// 機種名と JPEG のサムネイルを持つ APP1 ブロック。機種名の実データはサムネイルの前か後ろに置く
static Bytes ThumbnailExifBlock(unsigned int thumbLength, bool modelFirst) {
	const char model[] = "Test Camera";
	const unsigned int exifOffset = IFD0_OFFSET + IfdSize(2);
	const unsigned int ifd1Offset = exifOffset + IfdSize(1);
	const unsigned int dataOffset = ifd1Offset + IfdSize(3);
	const unsigned int modelOffset = modelFirst ? dataOffset : dataOffset + thumbLength;
	const unsigned int thumbOffset = modelFirst ? dataOffset + sizeof(model) : dataOffset;
	// 32x24 の SOF だけを持つサムネイル
	Bytes thumbnail = { 0xff, 0xd8, 0xff, 0xc0, 0, 0x11, 8, 0, 24, 0, 32 };
	thumbnail.resize(thumbLength);
	Bytes rest;
	AppendIfd(rest, { { 0x9000, 7, 4, 0x30333230 } }, 0);
	AppendIfd(rest, { { 0x103, 3, 1, 6 }, { 0x201, 4, 1, thumbOffset }, { 0x202, 4, 1, thumbLength } }, 0);
	if (modelFirst) {
		rest.insert(rest.end(), model, model + sizeof(model));
	}
	rest.insert(rest.end(), thumbnail.begin(), thumbnail.end());
	if (!modelFirst) {
		rest.insert(rest.end(), model, model + sizeof(model));
	}
	return ExifBlock({ { 0x110, 2, sizeof(model), modelOffset }, { 0x8769, 4, 1, exifOffset } }, rest, ifd1Offset);
}

TEST_CASE("サムネイルを持つ JPEG を保存しても、ほかの EXIF データを壊さない") {
	const CImageProcessingParams processing(0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0);
	struct { LPCTSTR Name; unsigned int ThumbLength; bool ModelFirst; } cases[] = {
		{ _T("after-small.jpg"), 64, false },
		{ _T("after-large.jpg"), 20000, false },
		{ _T("at-end.jpg"), 64, true },
	};
	TempDir temp;
	Loader loader;
	const Bytes baseline = ReadBytes(FixturePath(_T("baseline.jpg")));
	for (const auto& c : cases) {
		CAPTURE(ToUtf8(c.Name));
		Bytes block = ThumbnailExifBlock(c.ThumbLength, c.ModelFirst);
		Bytes jpeg = baseline;
		jpeg.insert(jpeg.begin() + 2, block.begin(), block.end());
		LoadResult original = loader.Load(temp.Write(c.Name, jpeg));
		REQUIRE(original.Image);
		REQUIRE_UNARY(original.Image->GetEXIFReader() != nullptr);
		REQUIRE(original.Image->GetEXIFReader()->GetThumbnailWidth() == 32);
		CString path = temp.Path(_T("saved-")) + c.Name;
		REQUIRE(CSaveImage::SaveImage(path, original.Image.get(), processing, PFLAG_None, true, false, false));
		LoadResult saved = loader.Load(path);
		REQUIRE(saved.Image);
		REQUIRE_UNARY(saved.Image->GetEXIFReader() != nullptr);
		CHECK(ToUtf8(saved.Image->GetEXIFReader()->GetCameraModel()) == "Test Camera");
		CHECK(saved.Image->GetEXIFReader()->GetThumbnailWidth() == 160);
		CheckQuadrants(*saved.Image);
	}
}
