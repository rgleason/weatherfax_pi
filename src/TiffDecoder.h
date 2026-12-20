/******************************************************************************
 *
 * Project:  OpenCPN
 * Purpose:  weather fax Plugin
 *
 ***************************************************************************
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 ***************************************************************************
 */

// A small TIFF reader, so faxes in TIFF format can be opened where the
// wxWidgets library has no TIFF support (OpenCPN on Android).
//
// It reads the first image of a file stored in strips: bilevel, gray,
// palette or RGB, uncompressed, PackBits or LZW, and bilevel CCITT
// modified Huffman, Group 3 (1D and 2D) and Group 4, the format the
// NOAA radiofax charts use. Tiled and BigTIFF files are refused.

#ifndef _TIFFDECODER_H_
#define _TIFFDECODER_H_

#include <cstddef>
#include <string>
#include <vector>

namespace tiffdecoder {

struct Image {
    int width = 0, height = 0;
    std::vector<unsigned char> rgb;  // width * height * 3 bytes
};

// true if the data starts with a TIFF header
bool IsTiff(const unsigned char *data, size_t size);

// decode the first image; on failure return false and say why in error
bool Decode(const unsigned char *data, size_t size, Image &image,
            std::string &error);

}  // namespace tiffdecoder

#endif
