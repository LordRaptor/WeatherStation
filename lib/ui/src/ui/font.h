#pragma once

#include <cstdint>

struct Glyph {
  uint16_t offset;  // first byte in Font::bitmaps; rows follow each other without padding
  uint8_t width;
  uint8_t height;
  int8_t left;  // from the pen position to the bitmap
  int8_t top;   // from the baseline up to the bitmap's first row
  uint8_t advance;
};

struct GlyphRange {
  uint16_t first;  // Unicode code points, inclusive
  uint16_t last;
  uint16_t index;  // of the first glyph
};

struct Font {
  const uint8_t* bitmaps;
  const Glyph* glyphs;
  const GlyphRange* ranges;
  uint8_t rangeCount;
  uint8_t size;  // pixels per em

  // Falls back to the replacement glyph; nullptr if the font has none.
  const Glyph* find(uint32_t codePoint) const;
};
