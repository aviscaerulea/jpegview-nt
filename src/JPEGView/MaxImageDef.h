#pragma once

// Sizes are in bytes

#ifdef _WIN64
const unsigned int MAX_JPEG_FILE_SIZE = 1024 * 1024 * 300;
#else
const unsigned int MAX_JPEG_FILE_SIZE = 1024 * 1024 * 50;
#endif

#ifdef _WIN64
const unsigned int MAX_PNG_FILE_SIZE = 1024 * 1024 * 300;
#else
const unsigned int MAX_PNG_FILE_SIZE = 1024 * 1024 * 50;
#endif

#ifdef _WIN64
const unsigned int MAX_WEBP_FILE_SIZE = 1024 * 1024 * 150;
#else
const unsigned int MAX_WEBP_FILE_SIZE = 1024 * 1024 * 50;
#endif

#ifdef _WIN64
const unsigned int MAX_JXL_FILE_SIZE = 1024 * 1024 * 150;
#else
const unsigned int MAX_JXL_FILE_SIZE = 1024 * 1024 * 50;
#endif

#ifdef _WIN64
const unsigned int MAX_HEIF_FILE_SIZE = 1024 * 1024 * 150;
#else
const unsigned int MAX_HEIF_FILE_SIZE = 1024 * 1024 * 50;
#endif

#ifdef _WIN64
const unsigned int MAX_PSD_FILE_SIZE = 1024 * 1024 * 500;
#else
const unsigned int MAX_PSD_FILE_SIZE = 1024 * 1024 * 100;
#endif

#ifdef _WIN64
const unsigned int MAX_BMP_FILE_SIZE = 1024 * 1024 * 500;
#else
const unsigned int MAX_BMP_FILE_SIZE = 1024 * 1024 * 100;
#endif

#ifdef _WIN64
const unsigned int MAX_SVG_FILE_SIZE = 1024 * 1024 * 50;
#else
const unsigned int MAX_SVG_FILE_SIZE = 1024 * 1024 * 20;
#endif

// this may be an artificial limitation and might make configurable, or ignore custom setting only for win32
#ifdef _WIN64
// Decoders compute stride * height in 32-bit int; above ~536M pixels the byte size wraps around
const unsigned int MAX_IMAGE_PIXELS = 1024 * 1024 * 500;
#else
const unsigned int MAX_IMAGE_PIXELS = 1024 * 1024 * 100;
#endif

// That must not be bigger than 65535 due to internal limitations
//
// unbounding (>65535) this causes crashes if HighQualityResampling=true
// but if it's false, some images load (so far png tested was corrupted)
const unsigned int MAX_IMAGE_DIMENSION = 65535;

// Maximum number of scans in a JPEG file, decoding takes time proportional to it even if the scans are empty
const int MAX_JPEG_SCANS = 500;

// Maximum nesting depth of the elements in a SVG file
const int MAX_SVG_ELEMENT_DEPTH = 256;
