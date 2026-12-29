
#pragma once

// Reads PNG images. An instance keeps the last animated image open to read its frames, and must be used by one thread only.
class PngReader
{
public:
#ifndef WINXP
	PngReader();
	~PngReader();
	PngReader(const PngReader&) = delete;
	PngReader& operator=(const PngReader&) = delete;

	// Returns data in 4 byte BGRA (must be freed with delete[]), NULL if the image cannot be read
	void* ReadImage(int& width,   // width of the image loaded.
		int& height,  // height of the image loaded.
		int& bpp,     // BYTES (not bits) PER PIXEL.
		bool& has_animation,     // if the image is animated
		int frame_index, // index of the frame to read
		int& frame_count, // number of frames
		int& frame_time, // frame duration in milliseconds
		void*& exif_chunk, // Pointer to Exif data (must be freed by caller)
		bool& outOfMemory, // set to true when no memory to read image
		const void* buffer, // memory address containing png compressed data, ignored while an animated image is open
		size_t sizebytes); // size of png compressed data

	// Closes the animated image
	void DeleteCache();

	// Returns true if PNG is unsupported by GDI+
	static bool MustUseLibpng(const void* buffer, size_t sizebytes);
#endif
	// Get EXIF Block
	static void* GetEXIFBlock(void* buffer, size_t sizebytes);

#ifndef WINXP
private:
	struct png_cache;
	png_cache& cache;
	bool BeginReading(bool& outOfMemory);
	bool ReadNextFrame(unsigned char* pixels);
	void DeleteCacheInternal(bool free_buffer);
#endif
};
