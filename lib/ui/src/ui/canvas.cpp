#include "ui/canvas.h"

#include <cmath>
#include <cstring>

namespace {

constexpr uint32_t kReplacement = 0xFFFD;
constexpr int kPlatePadding = 5;

const Glyph* findExact(const Font& font, uint32_t codePoint) {
  for (int i = 0; i < font.rangeCount; ++i) {
    const GlyphRange& range = font.ranges[i];
    if (codePoint >= range.first && codePoint <= range.last) {
      return &font.glyphs[range.index + (codePoint - range.first)];
    }
  }
  return nullptr;
}

int startOf(int x, int width, Align align) {
  if (align == Align::Center) return x - width / 2;
  return align == Align::Right ? x - width : x;
}

}  // namespace

const Glyph* Font::find(uint32_t codePoint) const {
  const Glyph* glyph = findExact(*this, codePoint);
  return glyph != nullptr ? glyph : findExact(*this, kReplacement);
}

uint32_t nextCodePoint(const char*& text) {
  const uint8_t first = static_cast<uint8_t>(*text);
  if (first == 0) return 0;
  ++text;
  if (first < 0x80) return first;

  int following;
  uint32_t code;
  uint32_t smallest;
  if ((first & 0xE0) == 0xC0) {
    following = 1;
    code = first & 0x1F;
    smallest = 0x80;
  } else if ((first & 0xF0) == 0xE0) {
    following = 2;
    code = first & 0x0F;
    smallest = 0x800;
  } else if ((first & 0xF8) == 0xF0) {
    following = 3;
    code = first & 0x07;
    smallest = 0x10000;
  } else {
    return kReplacement;
  }
  for (int i = 0; i < following; ++i) {
    const uint8_t next = static_cast<uint8_t>(*text);
    if ((next & 0xC0) != 0x80) return kReplacement;  // also stops at the terminator
    code = (code << 6) | (next & 0x3F);
    ++text;
  }
  return code < smallest ? kReplacement : code;
}

int textWidth(const Font& font, const char* text) {
  int width = 0;
  while (const uint32_t code = nextCodePoint(text)) {
    if (const Glyph* glyph = font.find(code)) width += glyph->advance;
  }
  return width;
}

bool Canvas::isBlack(int x, int y) const {
  if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) return false;
  return (pixels_[y * kStride + x / 8] & (0x80 >> (x % 8))) == 0;
}

void Canvas::setBoxListener(BoxListener listener, void* context) {
  listener_ = listener;
  listenerContext_ = context;
}

void Canvas::reportBox(const Box& box) {
  if (listener_ != nullptr && !box.empty()) listener_(listenerContext_, box);
}

void Canvas::clear() {
  memset(pixels_, 0xFF, sizeof(pixels_));
  clipped_ = false;
}

void Canvas::setPixel(int x, int y, bool black) {
  if (x < 0 || y < 0 || x >= kWidth || y >= kHeight) {
    clipped_ = true;
    return;
  }
  uint8_t& byte = pixels_[y * kStride + x / 8];
  const uint8_t mask = 0x80 >> (x % 8);
  byte = black ? byte & ~mask : byte | mask;
}

void Canvas::fillRect(const Box& box, bool black) {
  for (int y = box.top; y < box.bottom; ++y) {
    for (int x = box.left; x < box.right; ++x) setPixel(x, y, black);
  }
}

void Canvas::drawLine(float x0, float y0, float x1, float y1, float width) {
  const float radius = width / 2;
  const float dx = x1 - x0;
  const float dy = y1 - y0;
  const float lengthSquared = dx * dx + dy * dy;
  const int left = static_cast<int>(std::floor(std::fmin(x0, x1) - radius));
  const int right = static_cast<int>(std::ceil(std::fmax(x0, x1) + radius));
  const int top = static_cast<int>(std::floor(std::fmin(y0, y1) - radius));
  const int bottom = static_cast<int>(std::ceil(std::fmax(y0, y1) + radius));
  for (int y = top; y < bottom; ++y) {
    for (int x = left; x < right; ++x) {
      const float px = x + 0.5f - x0;
      const float py = y + 0.5f - y0;
      float along = lengthSquared > 0 ? (px * dx + py * dy) / lengthSquared : 0;
      along = std::fmin(1.0f, std::fmax(0.0f, along));
      const float ex = px - along * dx;
      const float ey = py - along * dy;
      if (ex * ex + ey * ey < radius * radius) setPixel(x, y, true);
    }
  }
}

void Canvas::drawBitmap(const Bitmap& bitmap, int x, int y) {
  const int stride = (bitmap.width + 7) / 8;
  for (int row = 0; row < bitmap.height; ++row) {
    for (int column = 0; column < bitmap.width; ++column) {
      if (bitmap.rows[row * stride + column / 8] & (0x80 >> (column % 8))) {
        setPixel(x + column, y + row, true);
      }
    }
  }
  reportBox({x, y, x + bitmap.width, y + bitmap.height});
}

Box Canvas::drawGlyphs(const Font& font, int x, int y, const char* text, bool black) {
  Box ink = {kWidth, kHeight, 0, 0};
  while (const uint32_t code = nextCodePoint(text)) {
    const Glyph* glyph = font.find(code);
    if (glyph == nullptr) continue;
    const uint8_t* bits = font.bitmaps + glyph->offset;
    const int left = x + glyph->left;
    const int top = y - glyph->top;
    for (int i = 0; i < glyph->width * glyph->height; ++i) {
      if (bits[i / 8] & (0x80 >> (i % 8))) {
        setPixel(left + i % glyph->width, top + i / glyph->width, black);
      }
    }
    if (glyph->width > 0) {
      if (left < ink.left) ink.left = left;
      if (top < ink.top) ink.top = top;
      if (left + glyph->width > ink.right) ink.right = left + glyph->width;
      if (top + glyph->height > ink.bottom) ink.bottom = top + glyph->height;
    }
    x += glyph->advance;
  }
  return ink;
}

void Canvas::drawText(const Font& font, int x, int y, const char* text, Align align) {
  reportBox(drawGlyphs(font, startOf(x, textWidth(font, text), align), y, text, true));
}

void Canvas::drawInvertedText(const Font& font, int x, int y, const char* text, Align align) {
  const int width = textWidth(font, text);
  const int start = startOf(x, width, align);
  // Room for descenders below and slightly more than the capital height above
  const Box plate = {start - kPlatePadding, y - font.size * 7 / 8, start + width + kPlatePadding,
                     y + font.size * 5 / 16};
  fillRect(plate);
  drawGlyphs(font, start, y, text, false);
  reportBox(plate);
}
