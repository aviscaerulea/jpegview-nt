
#pragma once

#include <vector>

// Reads JPEG XL images. An instance keeps the last animated image open to read its frames, and must be used by one thread only.
class JxlReader
{
public:
	JxlReader();
	~JxlReader();
	JxlReader(const JxlReader&) = delete;
	JxlReader& operator=(const JxlReader&) = delete;

	// Returns data in 4 byte BGRA (must be freed with delete[]), NULL if the image cannot be read
	void* ReadImage(int& width,   // width of the image loaded.
		int& height,  // height of the image loaded.
		int& bpp,     // BYTES (not bits) PER PIXEL.
		bool& has_animation,     // if the image is animated
		int frame_index, // index of the frame to read
		int& frame_count, // number of frames
		int& frame_time, // frame duration in milliseconds
		void*& exif, // Pointer to Exif data (must be freed by caller)
		bool& outOfMemory, // set to true when no memory to read image
		const void* buffer, // memory address containing jxl compressed data, ignored while an animated image is open
		int sizebytes); // size of jxl compressed data

	// Closes the animated image
	void DeleteCache();

private:
	struct jxl_cache;
	jxl_cache& cache;
	bool DecodeFrame(const uint8_t* jxl, size_t size, int frame_index, std::vector<uint8_t>* pixels, int& xsize,
		int& ysize, bool& have_animation, int& frame_count, int& frame_time, std::vector<uint8_t>* icc_profile, bool& outOfMemory);
};
