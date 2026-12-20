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

#include "TiffDecoder.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>

namespace tiffdecoder {

namespace {

// ---------------------------------------------------------------- CCITT codes

struct Code {
    int value;
    const char *bits;
};

// T.4 terminating and make-up codes for white runs
const Code white_codes[] = {
    {0, "00110101"},   {1, "000111"},     {2, "0111"},       {3, "1000"},
    {4, "1011"},       {5, "1100"},       {6, "1110"},       {7, "1111"},
    {8, "10011"},      {9, "10100"},      {10, "00111"},     {11, "01000"},
    {12, "001000"},    {13, "000011"},    {14, "110100"},    {15, "110101"},
    {16, "101010"},    {17, "101011"},    {18, "0100111"},   {19, "0001100"},
    {20, "0001000"},   {21, "0010111"},   {22, "0000011"},   {23, "0000100"},
    {24, "0101000"},   {25, "0101011"},   {26, "0010011"},   {27, "0100100"},
    {28, "0011000"},   {29, "00000010"},  {30, "00000011"},  {31, "00011010"},
    {32, "00011011"},  {33, "00010010"},  {34, "00010011"},  {35, "00010100"},
    {36, "00010101"},  {37, "00010110"},  {38, "00010111"},  {39, "00101000"},
    {40, "00101001"},  {41, "00101010"},  {42, "00101011"},  {43, "00101100"},
    {44, "00101101"},  {45, "00000100"},  {46, "00000101"},  {47, "00001010"},
    {48, "00001011"},  {49, "01010010"},  {50, "01010011"},  {51, "01010100"},
    {52, "01010101"},  {53, "00100100"},  {54, "00100101"},  {55, "01011000"},
    {56, "01011001"},  {57, "01011010"},  {58, "01011011"},  {59, "01001010"},
    {60, "01001011"},  {61, "00110010"},  {62, "00110011"},  {63, "00110100"},
    {64, "11011"},     {128, "10010"},    {192, "010111"},   {256, "0110111"},
    {320, "00110110"}, {384, "00110111"}, {448, "01100100"}, {512, "01100101"},
    {576, "01101000"}, {640, "01100111"}, {704, "011001100"},
    {768, "011001101"}, {832, "011010010"}, {896, "011010011"},
    {960, "011010100"}, {1024, "011010101"}, {1088, "011010110"},
    {1152, "011010111"}, {1216, "011011000"}, {1280, "011011001"},
    {1344, "011011010"}, {1408, "011011011"}, {1472, "010011000"},
    {1536, "010011001"}, {1600, "010011010"}, {1664, "011000"},
    {1728, "010011011"},
};

// T.4 terminating and make-up codes for black runs
const Code black_codes[] = {
    {0, "0000110111"},    {1, "010"},           {2, "11"},
    {3, "10"},            {4, "011"},           {5, "0011"},
    {6, "0010"},          {7, "00011"},         {8, "000101"},
    {9, "000100"},        {10, "0000100"},      {11, "0000101"},
    {12, "0000111"},      {13, "00000100"},     {14, "00000111"},
    {15, "000011000"},    {16, "0000010111"},   {17, "0000011000"},
    {18, "0000001000"},   {19, "00001100111"},  {20, "00001101000"},
    {21, "00001101100"},  {22, "00000110111"},  {23, "00000101000"},
    {24, "00000010111"},  {25, "00000011000"},  {26, "000011001010"},
    {27, "000011001011"}, {28, "000011001100"}, {29, "000011001101"},
    {30, "000001101000"}, {31, "000001101001"}, {32, "000001101010"},
    {33, "000001101011"}, {34, "000011010010"}, {35, "000011010011"},
    {36, "000011010100"}, {37, "000011010101"}, {38, "000011010110"},
    {39, "000011010111"}, {40, "000001101100"}, {41, "000001101101"},
    {42, "000011011010"}, {43, "000011011011"}, {44, "000001010100"},
    {45, "000001010101"}, {46, "000001010110"}, {47, "000001010111"},
    {48, "000001100100"}, {49, "000001100101"}, {50, "000001010010"},
    {51, "000001010011"}, {52, "000000100100"}, {53, "000000110111"},
    {54, "000000111000"}, {55, "000000100111"}, {56, "000000101000"},
    {57, "000001011000"}, {58, "000001011001"}, {59, "000000101011"},
    {60, "000000101100"}, {61, "000001011010"}, {62, "000001100110"},
    {63, "000001100111"}, {64, "0000001111"},    {128, "000011001000"},
    {192, "000011001001"}, {256, "000001011011"}, {320, "000000110011"},
    {384, "000000110100"}, {448, "000000110101"}, {512, "0000001101100"},
    {576, "0000001101101"}, {640, "0000001001010"}, {704, "0000001001011"},
    {768, "0000001001100"}, {832, "0000001001101"}, {896, "0000001110010"},
    {960, "0000001110011"}, {1024, "0000001110100"}, {1088, "0000001110101"},
    {1152, "0000001110110"}, {1216, "0000001110111"}, {1280, "0000001010010"},
    {1344, "0000001010011"}, {1408, "0000001010100"}, {1472, "0000001010101"},
    {1536, "0000001011010"}, {1600, "0000001011011"}, {1664, "0000001100100"},
    {1728, "0000001100101"},
};

// make-up codes shared by white and black runs
const Code extended_codes[] = {
    {1792, "00000001000"},  {1856, "00000001100"},  {1920, "00000001101"},
    {1984, "000000010010"}, {2048, "000000010011"}, {2112, "000000010100"},
    {2176, "000000010101"}, {2240, "000000010110"}, {2304, "000000010111"},
    {2368, "000000011100"}, {2432, "000000011101"}, {2496, "000000011110"},
    {2560, "000000011111"},
};

enum Mode { PASS, HORIZONTAL, V0, VR1, VR2, VR3, VL1, VL2, VL3 };

const Code mode_codes[] = {
    {V0, "1"},         {VR1, "011"},     {VL1, "010"},
    {HORIZONTAL, "001"}, {PASS, "0001"}, {VR2, "000011"},
    {VL2, "000010"},   {VR3, "0000011"}, {VL3, "0000010"},
};

const int vertical_offset[] = {0, 0, 0, 1, 2, 3, -1, -2, -3};

// a code table: (length << 16 | code) -> value
class CodeTable {
public:
    template <size_t N>
    void Add(const Code (&codes)[N]) {
        for (const Code &c : codes) {
            uint32_t code = 0;
            int length = 0;
            for (const char *b = c.bits; *b; b++, length++)
                code = code << 1 | (*b == '1');
            m_map[Key(length, code)] = c.value;
            m_maxlength = std::max(m_maxlength, length);
        }
    }

    bool Find(int length, uint32_t code, int &value) const {
        auto it = m_map.find(Key(length, code));
        if (it == m_map.end()) return false;
        value = it->second;
        return true;
    }

    int MaxLength() const { return m_maxlength; }

private:
    static uint32_t Key(int length, uint32_t code) {
        return (uint32_t)length << 16 | code;
    }
    std::unordered_map<uint32_t, int> m_map;
    int m_maxlength = 0;
};

struct CodeTables {
    CodeTable white, black, mode;
    CodeTables() {
        white.Add(white_codes);
        white.Add(extended_codes);
        black.Add(black_codes);
        black.Add(extended_codes);
        mode.Add(mode_codes);
    }
};

const CodeTables &Tables() {
    static const CodeTables tables;
    return tables;
}

class BitReader {
public:
    BitReader(const unsigned char *data, size_t size, bool lsb_first)
        : m_data(data), m_bits(size * 8), m_lsb_first(lsb_first) {}

    // -1 at the end of the data
    int Bit() {
        if (m_pos >= m_bits) return -1;
        unsigned char byte = m_data[m_pos / 8];
        int shift = m_lsb_first ? (int)(m_pos % 8) : 7 - (int)(m_pos % 8);
        m_pos++;
        return byte >> shift & 1;
    }

    void ByteAlign() { m_pos = (m_pos + 7) / 8 * 8; }
    size_t Position() const { return m_pos; }
    void Seek(size_t pos) { m_pos = pos; }
    bool AtEnd() const { return m_pos >= m_bits; }

private:
    const unsigned char *m_data;
    size_t m_bits, m_pos = 0;
    bool m_lsb_first;
};

// read one code of a table, -1 if none matches
int ReadCode(BitReader &bits, const CodeTable &table) {
    uint32_t code = 0;
    for (int length = 1; length <= table.MaxLength(); length++) {
        int bit = bits.Bit();
        if (bit < 0) return -1;
        code = code << 1 | bit;
        int value;
        if (table.Find(length, code, value)) return value;
    }
    return -1;
}

// a run is any number of make-up codes and one terminating code
int ReadRun(BitReader &bits, bool black) {
    const CodeTable &table = black ? Tables().black : Tables().white;
    int run = 0;
    for (;;) {
        int value = ReadCode(bits, table);
        if (value < 0) return -1;
        run += value;
        if (value < 64) return run;
    }
}

// skip an EOL code (eleven or more zeros then a one) if one is next
bool SkipEol(BitReader &bits) {
    size_t start = bits.Position();
    int zeros = 0, bit;
    while ((bit = bits.Bit()) == 0) zeros++;
    if (bit == 1 && zeros >= 11) return true;
    bits.Seek(start);
    return false;
}

// A coded line is held as its changing elements: the positions where the
// color changes, first from white to black, then back, and so on.

bool Decode1DRow(BitReader &bits, int width, std::vector<int> &changes) {
    changes.clear();
    int a0 = 0;
    bool black = false;
    while (a0 < width) {
        int run = ReadRun(bits, black);
        if (run < 0) return false;
        a0 = std::min(a0 + run, width);
        changes.push_back(a0);
        black = !black;
    }
    return true;
}

bool Decode2DRow(BitReader &bits, int width, const std::vector<int> &ref,
                 std::vector<int> &changes) {
    changes.clear();
    int a0 = -1;  // the imaginary white element before the line
    bool black = false;
    size_t i = 0;
    while (a0 < width) {
        // b1: the first change on the reference line right of a0 to the
        // color opposite a0's; changes to black sit at even indices
        // (a0 can move left of the last b1 after a VL code: back up)
        while (i > 0 && ref[i - 1] > a0) i--;
        while (i < ref.size() && (ref[i] <= a0 || (int)(i & 1) != black)) i++;
        int b1 = i < ref.size() ? ref[i] : width;
        int b2 = i + 1 < ref.size() ? ref[i + 1] : width;

        int mode = ReadCode(bits, Tables().mode);
        if (mode < 0) return false;

        int start = std::max(a0, 0);
        if (mode == PASS) {
            a0 = b2;
        } else if (mode == HORIZONTAL) {
            int run1 = ReadRun(bits, black);
            int run2 = run1 < 0 ? -1 : ReadRun(bits, !black);
            if (run2 < 0) return false;
            int a1 = std::min(start + run1, width);
            int a2 = std::min(a1 + run2, width);
            changes.push_back(a1);
            changes.push_back(a2);
            a0 = a2;
        } else {
            int a1 = b1 + vertical_offset[mode];
            if (a1 < start || a1 > width) return false;
            changes.push_back(a1);
            a0 = a1;
            black = !black;
        }
    }
    return true;
}

// black-run flags of a line -> one sample per pixel, 1 for black runs
void RenderRow(const std::vector<int> &changes, int width,
               unsigned char *row) {
    std::fill(row, row + width, (unsigned char)0);
    for (size_t i = 0; i < changes.size(); i += 2) {
        int from = changes[i];
        int to = i + 1 < changes.size() ? changes[i + 1] : width;
        from = std::min(std::max(from, 0), width);
        to = std::min(std::max(to, from), width);
        std::fill(row + from, row + to, (unsigned char)1);
    }
}

enum Compression {
    COMPRESSION_NONE = 1,
    COMPRESSION_CCITT_RLE = 2,
    COMPRESSION_CCITT_T4 = 3,
    COMPRESSION_CCITT_T6 = 4,
    COMPRESSION_LZW = 5,
    COMPRESSION_PACKBITS = 32773,
};

// decode a CCITT strip into rows of one sample per pixel (1 = black run)
bool DecodeCcittStrip(const unsigned char *data, size_t size, int compression,
                      unsigned t4options, bool lsb_first, int width, int rows,
                      unsigned char *out, std::string &error) {
    if (compression == COMPRESSION_CCITT_T4 && (t4options & 2)) {
        error = "uncompressed CCITT mode is not supported";
        return false;
    }
    BitReader bits(data, size, lsb_first);
    std::vector<int> ref = {width, width}, changes;
    bool two_d = compression == COMPRESSION_CCITT_T4 && (t4options & 1);
    for (int row = 0; row < rows; row++) {
        bool ok;
        if (compression == COMPRESSION_CCITT_T6) {
            ok = Decode2DRow(bits, width, ref, changes);
        } else if (compression == COMPRESSION_CCITT_RLE) {
            bits.ByteAlign();
            ok = Decode1DRow(bits, width, changes);
        } else {
            while (SkipEol(bits)) {
            }
            bool one_d = true;
            if (two_d) one_d = bits.Bit() == 1;
            ok = one_d ? Decode1DRow(bits, width, changes)
                       : Decode2DRow(bits, width, ref, changes);
        }
        if (!ok) {
            // the data ends early or is damaged: keep the rows decoded
            if (row == 0) {
                error = "the CCITT fax data could not be decoded";
                return false;
            }
            break;
        }
        RenderRow(changes, width, out + (size_t)row * width);
        ref = changes;
        ref.push_back(width);
        ref.push_back(width);
    }
    return true;
}

// ------------------------------------------------- other compressions

bool PackBitsDecode(const unsigned char *in, size_t size,
                    std::vector<unsigned char> &out, size_t expected) {
    size_t i = 0;
    while (i < size && out.size() < expected) {
        int n = (signed char)in[i++];
        if (n >= 0) {
            size_t count = std::min((size_t)n + 1, size - i);
            out.insert(out.end(), in + i, in + i + count);
            i += count;
        } else if (n != -128) {
            if (i >= size) break;
            out.insert(out.end(), (size_t)(1 - n), in[i++]);
        }
    }
    return true;
}

bool LzwDecode(const unsigned char *in, size_t size,
               std::vector<unsigned char> &out, size_t expected) {
    const int CLEAR = 256, END = 257;
    std::vector<int> prefix(4096), first(4096);
    std::vector<unsigned char> suffix(4096), stack;
    for (int c = 0; c < 256; c++) {
        prefix[c] = -1;
        first[c] = c;
        suffix[c] = (unsigned char)c;
    }

    size_t bitpos = 0, bits = size * 8;
    auto read = [&](int width) {
        if (bitpos + width > bits) return -1;
        int code = 0;
        for (int b = 0; b < width; b++, bitpos++)
            code = code << 1 | (in[bitpos / 8] >> (7 - bitpos % 8) & 1);
        return code;
    };
    auto emit = [&](int code) {
        stack.clear();
        for (; code >= 0; code = prefix[code]) stack.push_back(suffix[code]);
        out.insert(out.end(), stack.rbegin(), stack.rend());
    };

    int width = 9, next = 258, old = -1;
    while (out.size() < expected) {
        int code = read(width);
        if (code < 0 || code == END) break;
        if (code == CLEAR) {
            width = 9;
            next = 258;
            old = -1;
            continue;
        }
        if (old < 0) {
            if (code > 255) return false;
            emit(code);
            old = code;
            continue;
        }
        int added_first;
        if (code < next) {
            emit(code);
            added_first = first[code];
        } else if (code == next) {
            added_first = first[old];
            emit(old);
            out.push_back((unsigned char)added_first);
        } else
            return false;
        if (next < 4096) {
            prefix[next] = old;
            suffix[next] = (unsigned char)added_first;
            first[next] = first[old];
            next++;
        }
        old = code;
        // TIFF LZW changes the code width one code early
        if (next >= (1 << width) - 1 && width < 12) width++;
    }
    return true;
}

// ---------------------------------------------------------------- the file

class Reader {
public:
    Reader(const unsigned char *data, size_t size)
        : m_data(data), m_size(size), m_little(size >= 2 && data[0] == 'I') {}

    bool LittleEndian() const { return m_little; }

    bool U8(size_t off, unsigned &v) const {
        if (off >= m_size) return false;
        v = m_data[off];
        return true;
    }
    bool U16(size_t off, unsigned &v) const {
        if (off + 2 > m_size) return false;
        v = m_little ? m_data[off] | m_data[off + 1] << 8
                     : m_data[off] << 8 | m_data[off + 1];
        return true;
    }
    bool U32(size_t off, uint32_t &v) const {
        if (off + 4 > m_size) return false;
        const unsigned char *p = m_data + off;
        v = m_little ? (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24
                     : (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
        return true;
    }

private:
    const unsigned char *m_data;
    size_t m_size;
    bool m_little;
};

struct Directory {
    std::unordered_map<unsigned, std::vector<uint32_t>> tags;

    uint32_t Get(unsigned tag, uint32_t def) const {
        auto it = tags.find(tag);
        return it == tags.end() || it->second.empty() ? def : it->second[0];
    }
    const std::vector<uint32_t> *Array(unsigned tag) const {
        auto it = tags.find(tag);
        return it == tags.end() ? nullptr : &it->second;
    }
};

bool ReadDirectory(const Reader &r, Directory &dir, std::string &error) {
    uint32_t offset;
    unsigned count;
    if (!r.U32(4, offset) || !r.U16(offset, count)) {
        error = "the TIFF directory is missing";
        return false;
    }
    for (unsigned n = 0; n < count; n++) {
        size_t entry = offset + 2 + 12 * (size_t)n;
        unsigned tag, type;
        uint32_t values;
        if (!r.U16(entry, tag) || !r.U16(entry + 2, type) ||
            !r.U32(entry + 4, values)) {
            error = "the TIFF directory is truncated";
            return false;
        }
        size_t width;
        switch (type) {
            case 1: case 2: case 6: case 7: width = 1; break;  // bytes
            case 3: case 8: width = 2; break;                  // shorts
            case 4: case 9: width = 4; break;                  // longs
            default: continue;  // rationals and the like: not needed
        }
        if (values > (1u << 24)) continue;
        size_t at = entry + 8;
        if (width * values > 4) {
            uint32_t pointer;
            r.U32(entry + 8, pointer);
            at = pointer;
        }
        std::vector<uint32_t> &v = dir.tags[tag];
        v.resize(values);
        for (uint32_t i = 0; i < values; i++) {
            bool ok;
            if (width == 1) {
                unsigned b;
                ok = r.U8(at + i, b);
                v[i] = b;
            } else if (width == 2) {
                unsigned s;
                ok = r.U16(at + 2 * i, s);
                v[i] = s;
            } else
                ok = r.U32(at + 4 * i, v[i]);
            if (!ok) {
                error = "a TIFF tag points past the end of the file";
                return false;
            }
        }
    }
    return true;
}

}  // namespace

bool IsTiff(const unsigned char *data, size_t size) {
    return size >= 8 &&
           ((data[0] == 'I' && data[1] == 'I' && data[2] == 42 && data[3] == 0) ||
            (data[0] == 'M' && data[1] == 'M' && data[2] == 0 && data[3] == 42));
}

bool Decode(const unsigned char *data, size_t size, Image &image,
            std::string &error) {
    if (!IsTiff(data, size)) {
        error = size >= 4 && data[2] == 43 ? "BigTIFF files are not supported"
                                           : "not a TIFF file";
        return false;
    }
    Reader r(data, size);
    Directory dir;
    if (!ReadDirectory(r, dir, error)) return false;

    const uint32_t width = dir.Get(256, 0), height = dir.Get(257, 0);
    const unsigned compression = dir.Get(259, COMPRESSION_NONE);
    const unsigned photometric = dir.Get(262, 0);
    const bool lsb_first = dir.Get(266, 1) == 2;
    const unsigned spp = dir.Get(277, 1);
    const uint32_t rows_per_strip = std::max<uint32_t>(dir.Get(278, height), 1);
    const unsigned planar = dir.Get(284, 1);
    const unsigned predictor = dir.Get(317, 1);
    const std::vector<uint32_t> *bps_array = dir.Array(258);
    const unsigned bps = bps_array && !bps_array->empty() ? (*bps_array)[0] : 1;
    const std::vector<uint32_t> *offsets = dir.Array(273);
    const std::vector<uint32_t> *counts = dir.Array(279);

    if (width == 0 || height == 0 || (uint64_t)width * height > 200000000) {
        error = "the image size is invalid";
        return false;
    }
    if (dir.Array(322) || dir.Array(324)) {
        error = "tiled TIFF images are not supported";
        return false;
    }
    if (!offsets || offsets->empty()) {
        error = "the image has no strips";
        return false;
    }
    bool ccitt = compression == COMPRESSION_CCITT_RLE ||
                 compression == COMPRESSION_CCITT_T4 ||
                 compression == COMPRESSION_CCITT_T6;
    if (!ccitt && compression != COMPRESSION_NONE &&
        compression != COMPRESSION_LZW && compression != COMPRESSION_PACKBITS) {
        error = "TIFF compression " + std::to_string(compression) +
                " is not supported";
        return false;
    }
    if (planar != 1 && spp > 1) {
        error = "planar TIFF images are not supported";
        return false;
    }
    if (bps != 1 && bps != 2 && bps != 4 && bps != 8 && bps != 16) {
        error = std::to_string(bps) + " bit samples are not supported";
        return false;
    }
    if (photometric > 3 || (photometric == 2 && spp < 3) ||
        (photometric == 3 && !dir.Array(320))) {
        error = "TIFF color type " + std::to_string(photometric) +
                " is not supported";
        return false;
    }

    // decode every strip into whole rows of samples
    const size_t row_bytes = ccitt ? width : ((size_t)width * spp * bps + 7) / 8;
    std::vector<unsigned char> raw(row_bytes * height);
    for (size_t s = 0; s < offsets->size(); s++) {
        uint64_t first_row = (uint64_t)s * rows_per_strip;
        if (first_row >= height) break;
        int rows = (int)std::min<uint64_t>(rows_per_strip, height - first_row);
        size_t off = (*offsets)[s];
        size_t len = counts && s < counts->size() ? (*counts)[s] : size - off;
        if (off >= size) {
            error = "a TIFF strip points past the end of the file";
            return false;
        }
        len = std::min(len, size - off);
        unsigned char *dest = raw.data() + first_row * row_bytes;
        size_t expected = rows * row_bytes;

        if (ccitt) {
            if (!DecodeCcittStrip(data + off, len, compression, dir.Get(292, 0),
                                  lsb_first, width, rows, dest, error))
                return false;
            continue;
        }
        std::vector<unsigned char> strip;
        if (compression == COMPRESSION_NONE)
            strip.assign(data + off, data + off + std::min(len, expected));
        else if (compression == COMPRESSION_PACKBITS)
            PackBitsDecode(data + off, len, strip, expected);
        else if (!LzwDecode(data + off, len, strip, expected)) {
            error = "the LZW data could not be decoded";
            return false;
        }
        std::copy(strip.begin(), strip.begin() + std::min(strip.size(), expected),
                  dest);
        if (predictor == 2 && bps == 8)
            for (int y = 0; y < rows; y++) {
                unsigned char *row = dest + y * row_bytes;
                for (size_t x = spp; x < (size_t)width * spp; x++)
                    row[x] += row[x - spp];
            }
    }

    // samples -> RGB
    image.width = width;
    image.height = height;
    image.rgb.assign((size_t)width * height * 3, 0);
    const std::vector<uint32_t> *colormap = dir.Array(320);
    const unsigned sample_bits = ccitt ? 8 : bps;
    const unsigned max = ccitt ? 1 : (1u << std::min(bps, 8u)) - 1;
    for (uint32_t y = 0; y < height; y++) {
        const unsigned char *row = raw.data() + y * row_bytes;
        unsigned char *out = image.rgb.data() + (size_t)y * width * 3;
        for (uint32_t x = 0; x < width; x++, out += 3) {
            unsigned v[3];
            unsigned n = photometric == 2 ? 3 : 1;
            for (unsigned c = 0; c < n; c++) {
                size_t sample = (size_t)x * (ccitt ? 1 : spp) + c;
                if (sample_bits == 16)  // keep the high byte
                    v[c] = row[sample * 2 + (r.LittleEndian() ? 1 : 0)];
                else if (sample_bits == 8)
                    v[c] = row[sample];
                else {
                    size_t bit = sample * sample_bits;
                    v[c] = row[bit / 8] >> (8 - sample_bits - bit % 8) &
                           ((1 << sample_bits) - 1);
                }
            }
            if (photometric == 3) {
                size_t entries = (size_t)1 << bps;
                if (colormap->size() >= 3 * entries && v[0] < entries) {
                    out[0] = (unsigned char)((*colormap)[v[0]] >> 8);
                    out[1] = (unsigned char)((*colormap)[entries + v[0]] >> 8);
                    out[2] = (unsigned char)((*colormap)[2 * entries + v[0]] >> 8);
                }
            } else if (photometric == 2) {
                for (int c = 0; c < 3; c++)
                    out[c] = (unsigned char)(bps == 8 || bps == 16 ? v[c] : v[c] * 255 / max);
            } else {
                unsigned g = bps == 16 && !ccitt ? v[0] : v[0] * 255 / max;
                if (photometric == 0) g = 255 - g;  // white is zero
                out[0] = out[1] = out[2] = (unsigned char)g;
            }
        }
    }
    return true;
}

}  // namespace tiffdecoder
