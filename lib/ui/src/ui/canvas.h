#pragma once

#include <cstddef>
#include <cstdint>

#include "ui/font.h"

// Pixel bounds, right and bottom exclusive
struct Box {
  int left;
  int top;
  int right;
  int bottom;

  bool empty() const { return left >= right || top >= bottom; }
};

// Rows start at a byte, most significant bit first, 1 = black
struct Bitmap {
  uint16_t width;
  uint16_t height;
  const uint8_t* rows;
};

enum class Align : uint8_t { Left, Center, Right };

// 792x272, 1 bit per pixel, row-major, most significant bit first, 1 = white
class Canvas {
 public:
  static constexpr int kWidth = 792;
  static constexpr int kHeight = 272;
  static constexpr int kStride = kWidth / 8;

  using BoxListener = void (*)(void* context, const Box& box);

  Canvas() { clear(); }

  const uint8_t* data() const { return pixels_; }
  bool isBlack(int x, int y) const;
  bool clipped() const { return clipped_; }  // something was drawn outside

  // Reports the bounds of every text and icon, so that tests can check the layout.
  void setBoxListener(BoxListener listener, void* context);
  void reportBox(const Box& box);

  void clear();
  void setPixel(int x, int y, bool black);
  void fillRect(const Box& box, bool black = true);
  // Round caps. Coordinates are continuous: pixel n covers n to n + 1.
  void drawLine(float x0, float y0, float x1, float y1, float width);

  // Draws only the black pixels.
  void drawBitmap(const Bitmap& bitmap, int x, int y);

  // UTF-8. x is the left edge, centre or right edge, y the baseline.
  void drawText(const Font& font, int x, int y, const char* text, Align align = Align::Left);
  // White on a black plate
  void drawInvertedText(const Font& font, int x, int y, const char* text,
                        Align align = Align::Left);

 private:
  Box drawGlyphs(const Font& font, int x, int y, const char* text, bool black);

  uint8_t pixels_[kStride * kHeight];
  bool clipped_ = false;
  BoxListener listener_ = nullptr;
  void* listenerContext_ = nullptr;
};

// Reads one code point and advances; invalid bytes give U+FFFD. Returns 0 at the end.
uint32_t nextCodePoint(const char*& text);

int textWidth(const Font& font, const char* text);
