#include "stdafx.h"

#include "WEBPWrapper.h"
#include "webp/decode.h"
#include "webp/encode.h"
#include "webp/demux.h"
#include "MaxImageDef.h"
#include "Helpers.h"
#include "ICCProfileTransform.h"

struct WebpReaderWriter::webp_cache {
	WebPAnimDecoder* decoder;
	WebPData data;
	int prev_frame_timestamp;
	int next_frame; // index of the frame that the decoder returns next
	int width;
	int height;
	void* transform;
};

WebpReaderWriter::WebpReaderWriter() : cache(*new webp_cache{ 0 }) {}

WebpReaderWriter::~WebpReaderWriter() {
	DeleteCache();
	delete &cache;
}

void* WebpReaderWriter::ReadImage(int& width,
	int& height,
	int& nchannels,
	bool& has_animation,
	int frame_index,
	int& frame_count,
	int& frame_time,
	void*& exif_chunk,
	bool& outOfMemory,
	const void* buffer,
	int sizebytes)
{
	uint8* pPixelData = NULL;
	WebPBitstreamFeatures features;
	width = height = 0;
	nchannels = 4;
	outOfMemory = false;
	exif_chunk = NULL;

	if (!cache.decoder || !cache.data.bytes) {
		if (!WebPGetInfo((const uint8_t*)buffer, sizebytes, &width, &height)) {
			return NULL;
		}
		if (width > MAX_IMAGE_DIMENSION || height > MAX_IMAGE_DIMENSION) {
			return NULL;
		}
		if (WebPGetFeatures((const uint8_t*)buffer, sizebytes, &features) != VP8_STATUS_OK) {
			return NULL;
		}
		if ((double)width * height > MAX_IMAGE_PIXELS) {
			outOfMemory = true;
			return NULL;
		}

		// Check for ICCP chunk
		WebPData data;
		data.bytes = (const uint8_t*)buffer;
		data.size = sizebytes;
		WebPDemuxer* demuxer = WebPDemux(&data);
		WebPChunkIterator chunk_iter;
		void* transform = NULL;
		
		if (WebPDemuxGetChunk(demuxer, "ICCP", 1, &chunk_iter))
			transform = ICCProfileTransform::CreateTransform(chunk_iter.chunk.bytes, chunk_iter.chunk.size, ICCProfileTransform::FORMAT_BGRA);
		WebPDemuxReleaseChunkIterator(&chunk_iter);
		if (WebPDemuxGetChunk(demuxer, "EXIF", 1, &chunk_iter)) {
			WebPData exif = chunk_iter.chunk;
			if (exif.size > 8 && exif.size < 65528 && exif.bytes != NULL) {
				exif_chunk = malloc(exif.size + 10);
				if (exif_chunk != NULL) {
					memcpy(exif_chunk, "\xFF\xE1\0\0Exif\0\0", 10);
					*((unsigned short*)exif_chunk + 1) = _byteswap_ushort(exif.size + 8);
					memcpy((uint8_t*)exif_chunk + 10, exif.bytes, exif.size);
				}
			}
		}
		WebPDemuxReleaseChunkIterator(&chunk_iter);
		WebPDemuxDelete(demuxer);

		has_animation = features.has_animation;
		if (!has_animation) {
			int nStride = width * nchannels;
			size_t size = (size_t)height * nStride;
			pPixelData = new(std::nothrow) unsigned char[size];
			if (pPixelData == NULL) {
				outOfMemory = true;
				ICCProfileTransform::DeleteTransform(transform);
				return NULL;
			}
			if (WebPDecodeBGRAInto((const uint8_t*)buffer, sizebytes, pPixelData, size, nStride) == NULL) {
				delete[] pPixelData;
				ICCProfileTransform::DeleteTransform(transform);
				return NULL;
			}

			// ICCP transform in place
			ICCProfileTransform::DoTransform(transform, pPixelData, pPixelData, width, height);
			ICCProfileTransform::DeleteTransform(transform);

			return pPixelData;
		}
	
		// Cache WebP data and decoder to keep track of where we are in the file
		DeleteCache();
		WebPAnimDecoderOptions anim_config;
		WebPAnimDecoderOptionsInit(&anim_config);
		anim_config.color_mode = MODE_BGRA;
		uint8_t* cached_webp_bytes = new(std::nothrow) uint8_t[sizebytes];
		if (cached_webp_bytes == NULL) {
			outOfMemory = true;
			ICCProfileTransform::DeleteTransform(transform);
			return NULL;
		}
		memcpy(cached_webp_bytes, buffer, sizebytes);
		cache.data.bytes = cached_webp_bytes;
		cache.data.size = sizebytes;
		cache.decoder = WebPAnimDecoderNew(&cache.data, &anim_config);
		cache.width = width;
		cache.height = height;
		cache.transform = transform;
	}
	WebPAnimDecoder* decoder = cache.decoder;
	WebPData webp_data = cache.data;
	width = cache.width;
	height = cache.height;

	if (decoder == NULL) {
		return NULL;
	}

	pPixelData = new(std::nothrow) unsigned char[(size_t)width * height * nchannels];
	if (pPixelData == NULL) {
		outOfMemory = true;
		return NULL;
	}

	// The frames build on each other: going back means decoding from the first frame again
	if (frame_index < cache.next_frame) {
		WebPAnimDecoderReset(decoder);
		cache.next_frame = 0;
		cache.prev_frame_timestamp = 0;
	}
	int timestamp = 0;
	uint8_t* buf = NULL;
	while (cache.next_frame <= frame_index) {
		cache.prev_frame_timestamp = timestamp > 0 ? timestamp : cache.prev_frame_timestamp;
		if (!WebPAnimDecoderGetNext(decoder, &buf, &timestamp)) {
			delete[] pPixelData;
			return NULL;
		}
		cache.next_frame++;
	}

	// Set frametime and frame count
	WebPAnimInfo anim_info;
	WebPAnimDecoderGetInfo(decoder, &anim_info);
	frame_count = max(anim_info.frame_count, 1);
	has_animation = true;
	timestamp = max(timestamp, 0);
	frame_time = max(timestamp - cache.prev_frame_timestamp, 0);
	cache.prev_frame_timestamp = timestamp;

	// Try copying with ICCP transform
	if (!ICCProfileTransform::DoTransform(cache.transform, buf, pPixelData, width, height)) {
		// Copy frame to output buffer directly otherwise
		memcpy(pPixelData, buf, (size_t)width * height * nchannels);
	}

	return pPixelData;

}

void WebpReaderWriter::DeleteCache() {
	WebPAnimDecoderDelete(cache.decoder);
	delete[] cache.data.bytes;
	ICCProfileTransform::DeleteTransform(cache.transform);
	cache = { 0 };
}

void* WebpReaderWriter::Compress(const void* source,
	int width,
	int height,
	size_t& len,
	int quality,
	bool lossless) {

	uint8* pOutput = NULL;
	if (lossless)
		len = WebPEncodeLosslessBGR((uint8*)source, width, height, Helpers::DoPadding(width * 3, 4), &pOutput);
	else
		len = WebPEncodeBGR((uint8*)source, width, height, Helpers::DoPadding(width * 3, 4), (float)quality, &pOutput);
	return pOutput;
}

void WebpReaderWriter::FreeMemory(void* pointer) {
	free(pointer);
}
