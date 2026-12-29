
#pragma once

#include <vector>

// Reads AVIF images. An instance keeps the last animated image open to read its frames, and must be used by one thread only.
class AvifReader
{
public:
	AvifReader();
	~AvifReader();
	AvifReader(const AvifReader&) = delete;
	AvifReader& operator=(const AvifReader&) = delete;

	// Returns data in 4 byte BGRA (must be freed with delete[]), NULL if the image cannot be read
	void* ReadImage(int& width,   // width of the image loaded.
		int& height,  // height of the image loaded.
		int& bpp,     // BYTES (not bits) PER PIXEL.
		bool& has_animation,     // if the image is animated
		int frame_index, // index of frame
		int& frame_count, // number of frames
		int& frame_time, // frame duration in milliseconds
		void*& exif_chunk, // Pointer to Exif data (must be freed by caller)
		bool& outOfMemory, // set to true when no memory to read image
		const void* buffer, // memory address containing avif compressed data, ignored while an animated image is open
		int sizebytes); // size of avif compressed data

	// Closes the animated image
	void DeleteCache();

private:
	struct avif_cache;
	avif_cache& cache;
};
