#include "stdafx.h"

#include "PNGWrapper.h"

#ifndef WINXP
#include "png.h"
#include "MaxImageDef.h"
#include <new>

// Uncomment to build without APNG support
//#undef PNG_APNG_SUPPORTED

/*
 * Modified from "load4apng.c"
 * Original: https://sourceforge.net/projects/apng/files/libpng/examples/
 *
 * loads the requested frame of an APNG from memory (32bpp), decoding again from the first frame when an earlier one is requested,
 * including frames composition.
 *
 * needs apng-patched libpng.
 *
 * Copyright (c) 2012-2014 Max Stepin
 * maxst at users.sourceforge.net
 *
 * zlib license
 * ------------
 *
 * This software is provided 'as-is', without any express or implied
 * warranty.  In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not be
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 *
 */

struct PngReader::png_cache {
	png_structp png_ptr;
	png_infop info_ptr;
	png_uint_32 w0;
	png_uint_32 h0;
	png_uint_32 x0;
	png_uint_32 y0;
	unsigned short delay_num;
	unsigned short delay_den;
	unsigned char dop;
	unsigned char bop;
	bool first_is_hidden; // the first image of the file is not part of the animation
	bool canvas_is_empty; // no frame of the animation is drawn on the canvas yet
	png_bytepp rows_image;
	png_bytepp rows_frame;
	unsigned char* p_image;
	unsigned char* p_frame;
	unsigned char* p_temp;
	size_t size;
	unsigned int width;
	unsigned int height;
	unsigned int channels;
	unsigned int next_frame; // index of the frame that ReadNextFrame decodes next
	png_uint_32 frame_count;
	void* buffer;
	size_t buffer_size;
	size_t buffer_offset;
};

PngReader::PngReader() : cache(*new png_cache{ 0 }) {}

PngReader::~PngReader() {
	DeleteCache();
	delete &cache;
}

#ifdef PNG_APNG_SUPPORTED
static void BlendOver(unsigned char** rows_dst, unsigned char** rows_src, unsigned int x, unsigned int y, unsigned int w, unsigned int h)
{
	unsigned int  i, j;
	int u, v, al;

	for (j = 0; j < h; j++)
	{
		unsigned char* sp = rows_src[j];
		unsigned char* dp = rows_dst[j + y] + x * 4;

		for (i = 0; i < w; i++, sp += 4, dp += 4)
		{
			if (sp[3] == 255)
				memcpy(dp, sp, 4);
			else if (sp[3] != 0)
			{
				if (dp[3] != 0)
				{
					u = sp[3] * 255;
					v = (255 - sp[3]) * dp[3];
					al = u + v;
					dp[0] = (sp[0] * u + dp[0] * v) / al;
					dp[1] = (sp[1] * u + dp[1] * v) / al;
					dp[2] = (sp[2] * u + dp[2] * v) / al;
					dp[3] = al / 255;
				}
				else
					memcpy(dp, sp, 4);
			}
		}
	}
}
#endif

bool PngReader::ReadNextFrame(unsigned char* pixels)
{
	unsigned int j;
	size_t row_size = (size_t)cache.width * cache.channels;
	// libpng reports decoding errors by longjmp; the jmp_buf set in BeginReading belongs to a frame that has already returned
	if (setjmp(png_jmpbuf(cache.png_ptr)))
	{
		DeleteCacheInternal(true);
		return false;
	}
#ifdef PNG_APNG_SUPPORTED
	if (png_get_valid(cache.png_ptr, cache.info_ptr, PNG_INFO_acTL))
	{
		png_read_frame_head(cache.png_ptr, cache.info_ptr);
		png_get_next_frame_fcTL(cache.png_ptr, cache.info_ptr, &cache.w0, &cache.h0, &cache.x0, &cache.y0, &cache.delay_num, &cache.delay_den, &cache.dop, &cache.bop);
	}
	if (cache.canvas_is_empty)
	{
		cache.bop = PNG_BLEND_OP_SOURCE;
		if (cache.dop == PNG_DISPOSE_OP_PREVIOUS)
			cache.dop = PNG_DISPOSE_OP_BACKGROUND;
	}
#endif
	png_read_image(cache.png_ptr, cache.rows_frame);

#ifdef PNG_APNG_SUPPORTED
	if (cache.dop == PNG_DISPOSE_OP_PREVIOUS)
		memcpy(cache.p_temp, cache.p_image, cache.size);

	if (cache.bop == PNG_BLEND_OP_OVER)
		BlendOver(cache.rows_image, cache.rows_frame, cache.x0, cache.y0, cache.w0, cache.h0);
	else
#endif
		for (j = 0; j < cache.h0; j++)
			memcpy(cache.rows_image[j + cache.y0] + cache.x0 * 4, cache.rows_frame[j], cache.w0 * 4);

	if (pixels != NULL)
		for (j = 0; j < cache.height; j++)
			memcpy(pixels + j * row_size, cache.rows_image[j], row_size);

#ifdef PNG_APNG_SUPPORTED
	if (cache.dop == PNG_DISPOSE_OP_PREVIOUS)
		memcpy(cache.p_image, cache.p_temp, cache.size);
	else
		if (cache.dop == PNG_DISPOSE_OP_BACKGROUND)
			for (j = 0; j < cache.h0; j++)
				memset(cache.rows_image[j + cache.y0] + cache.x0 * 4, 0, cache.w0 * 4);
#endif
	return true;
}

bool PngReader::BeginReading(bool& outOfMemory)
{
	cache.png_ptr = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	if (cache.png_ptr == NULL)
		return false;
	// Everything allocated from here on is held by the cache, which the caller deletes on failure
	if (setjmp(png_jmpbuf(cache.png_ptr)))
		return false;
	cache.info_ptr = png_create_info_struct(cache.png_ptr);
	if (cache.info_ptr == NULL)
		return false;
	// ReadImage has removed the png signature from the buffer, so tell libpng that these 8 bytes are already handled
	png_set_sig_bytes(cache.png_ptr, 8);
	// custom read function so we can read from memory
	png_rw_ptr read_data_fn = [](png_structp png_ptr, png_bytep outbuffer, png_size_t sizebytes)
	{
		png_cache* reading = (png_cache*)png_get_io_ptr(png_ptr);
		if (sizebytes > reading->buffer_size - reading->buffer_offset)
			png_error(png_ptr, "Attempted to read out of bounds");
		memcpy(outbuffer, (char*)reading->buffer + reading->buffer_offset, sizebytes);
		reading->buffer_offset += sizebytes;
	};
	png_set_read_fn(cache.png_ptr, &cache, read_data_fn);
	png_read_info(cache.png_ptr, cache.info_ptr);
	png_set_expand(cache.png_ptr);
	png_set_strip_16(cache.png_ptr);
	png_set_gray_to_rgb(cache.png_ptr);
	png_set_add_alpha(cache.png_ptr, 0xff, PNG_FILLER_AFTER);
	png_set_bgr(cache.png_ptr);
	(void)png_set_interlace_handling(cache.png_ptr);
	png_read_update_info(cache.png_ptr, cache.info_ptr);
	cache.width = png_get_image_width(cache.png_ptr, cache.info_ptr);
	cache.height = png_get_image_height(cache.png_ptr, cache.info_ptr);
	if (cache.width > MAX_IMAGE_DIMENSION || cache.height > MAX_IMAGE_DIMENSION)
		return false;
	if ((double)cache.width * cache.height > MAX_IMAGE_PIXELS) {
		outOfMemory = true;
		return false;
	}
	cache.channels = png_get_channels(cache.png_ptr, cache.info_ptr);
	if (cache.channels != 4)
		return false;
	size_t rowbytes = png_get_rowbytes(cache.png_ptr, cache.info_ptr);
	cache.size = cache.height * rowbytes;
	cache.p_image = (unsigned char*)calloc(cache.size, 1);
	cache.p_frame = (unsigned char*)malloc(cache.size);
	cache.p_temp = (unsigned char*)malloc(cache.size);
	cache.rows_image = (png_bytepp)malloc(cache.height * sizeof(png_bytep));
	cache.rows_frame = (png_bytepp)malloc(cache.height * sizeof(png_bytep));
	if (!cache.p_image || !cache.p_frame || !cache.p_temp || !cache.rows_image || !cache.rows_frame) {
		outOfMemory = true;
		return false;
	}
	for (unsigned int j = 0; j < cache.height; j++) {
		cache.rows_image[j] = cache.p_image + j * rowbytes;
		cache.rows_frame[j] = cache.p_frame + j * rowbytes;
	}

	cache.w0 = cache.width;
	cache.h0 = cache.height;
	cache.frame_count = 1;
	cache.canvas_is_empty = true;
#ifdef PNG_APNG_SUPPORTED
	png_uint_32 plays = 0;
	cache.delay_num = 1;
	cache.delay_den = 10;
	if (png_get_valid(cache.png_ptr, cache.info_ptr, PNG_INFO_acTL)) {
		png_get_acTL(cache.png_ptr, cache.info_ptr, &cache.frame_count, &plays);
		cache.first_is_hidden = png_get_first_frame_is_hidden(cache.png_ptr, cache.info_ptr) != 0;
		if (cache.first_is_hidden)
			cache.frame_count--; // libpng counts the hidden image too
	}
#endif
	return cache.frame_count > 0;
}

void* PngReader::ReadImage(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int frame_index,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const void* buffer,
	size_t sizebytes)
{
	exif_chunk = NULL;
	if (!cache.buffer) {
		if (buffer == NULL || sizebytes <= 8)
			return NULL;
		cache.buffer = malloc(sizebytes-8);
		if (!cache.buffer) {
			outOfMemory = true;
			return NULL;
		}
		// copy everything except the PNG signature (first 8 bytes)
		memcpy(cache.buffer, (const char*)buffer+8, sizebytes-8);
		cache.buffer_size = sizebytes-8;
	}
	// The frames build on each other: going back means decoding from the first frame again
	if (cache.png_ptr == NULL || (unsigned int)frame_index < cache.next_frame) {
		DeleteCacheInternal(false);
		if (!BeginReading(outOfMemory)) {
			DeleteCache();
			return NULL;
		}
		if (cache.first_is_hidden) {
			if (!ReadNextFrame(NULL))
				return NULL;
			memset(cache.p_image, 0, cache.size);
		}
	}
	if ((unsigned int)frame_index >= cache.frame_count) {
		DeleteCache();
		return NULL;
	}

	unsigned char* pixels = new(std::nothrow) unsigned char[(size_t)cache.width * cache.height * cache.channels];
	if (pixels == NULL) {
		DeleteCache();
		outOfMemory = true;
		return NULL;
	}
	while (cache.next_frame <= (unsigned int)frame_index) {
		if (!ReadNextFrame(cache.next_frame == (unsigned int)frame_index ? pixels : NULL)) {
			delete[] pixels;
			return NULL;
		}
		cache.canvas_is_empty = false;
		cache.next_frame++;
	}

	width = cache.width;
	height = cache.height;
	nchannels = cache.channels;
	has_animation = (cache.frame_count > 1);
	frame_count = cache.frame_count;

	// https://wiki.mozilla.org/APNG_Specification
	// "If the denominator is 0, it is to be treated as if it were 100"
	if (!cache.delay_den)
		cache.delay_den = 100;
	frame_time = (int)(1000.0 * cache.delay_num / cache.delay_den);

	png_bytep exif = NULL;
	png_uint_32 exif_size = 0;
	png_get_eXIf_1(cache.png_ptr, cache.info_ptr, &exif_size, &exif);
	if (exif_size > 8 && exif_size < 65528 && exif != NULL) {
		exif_chunk = malloc(exif_size + 10);
		if (exif_chunk != NULL) {
			memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
			*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(exif_size + 8);
			memcpy((uint8_t*)exif_chunk + 10, exif, exif_size);
		}
		
	}
	if (!has_animation)
		DeleteCache();

	return pixels;
}

void PngReader::DeleteCacheInternal(bool free_buffer)
{
	// png_read_end(cache.png_ptr, cache.info_ptr);
	free(cache.rows_frame);
	free(cache.rows_image);
	free(cache.p_temp);
	free(cache.p_frame);
	free(cache.p_image);
	png_destroy_read_struct(&cache.png_ptr, &cache.info_ptr, NULL);
	void* temp_buffer = cache.buffer;
	size_t temp_buffer_size = cache.buffer_size;
	cache = { 0 };
	if (free_buffer) {
		free(temp_buffer);
	} else {
		cache.buffer = temp_buffer;
		cache.buffer_size = temp_buffer_size;
	}
}

void PngReader::DeleteCache() {
	DeleteCacheInternal(true);
}

bool PngReader::MustUseLibpng(const void* bufferIn, size_t sizebytes) {
	const char* buffer = (const char*)bufferIn;

	// GDI+ fails if the uncompressed image size is over INT_MAX
	if (sizebytes < 24) {
		return false;
	}
	unsigned int width = _byteswap_ulong(*(unsigned int*)(buffer + 16));
	unsigned int height = _byteswap_ulong(*(unsigned int*)(buffer + 20));
	if (4.0 * width * height > INT_MAX) {
		return true;
	}

	// GDI+ does not support APNG
	// Valid APNGs must have an acTL chunk before the first IDAT chunk, this lets us quickly determine if a PNG is animated
	size_t offset = 8; // skip PNG signature
	while (offset + 7 < sizebytes) {
		if (memcmp(buffer + offset + 4, "acTL", 4) == 0)
			return true;
		if (memcmp(buffer + offset + 4, "IDAT", 4) == 0)
			return false;
		unsigned int chunksize = *(unsigned int*)(buffer + offset);

		// PNG chunk sizes are big-endian and must be converted to little-endian
		chunksize = _byteswap_ulong(chunksize);

		// Prevent infinite loop
		if (chunksize > PNG_UINT_31_MAX) return false;

		// 12 comes from 4 bytes for chunk size, 4 for chunk name, and 4 for CRC32
		offset += chunksize + 12;
	}
	return false;
}
#else
#define PNG_UINT_31_MAX (0x7fffffff)
#endif

void* PngReader::GetEXIFBlock(void* buffer, size_t sizebytes) {
	size_t offset = 8; // skip PNG signature
	while (offset + 7 < sizebytes) {
		unsigned int chunksize = *(unsigned int*)((char*)buffer + offset);
		// PNG chunk sizes are big-endian and must be converted to little-endian
		chunksize = _byteswap_ulong(chunksize);

		if (memcmp((char*)buffer + offset + 4, "eXIf", 4) == 0 && chunksize < 65528 && offset + chunksize + 7 < sizebytes) {
			void* exif_chunk = malloc(chunksize + 10);
			if (exif_chunk != NULL) {
				memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
				*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(chunksize + 8);
				memcpy((char*)exif_chunk + 10, (char*)buffer + offset + 8, chunksize);
			}
			return exif_chunk;
		}

		// Prevent infinite loop
		if (chunksize > PNG_UINT_31_MAX) return NULL;

		// 12 comes from 4 bytes for chunk size, 4 for chunk name, and 4 for CRC32
		offset += chunksize + 12;
	}
	return NULL;
}
