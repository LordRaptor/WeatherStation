#include "ui/icons.h"

#include <cmath>

namespace {

// Icons are designed on a 48x48 grid. Strokes and important edges snap to whole pixels.
constexpr float kGrid = 48;

struct Point {
  float x;
  float y;
};

bool inCircle(Point p, float cx, float cy, float radius) {
  const float dx = p.x - cx;
  const float dy = p.y - cy;
  return dx * dx + dy * dy < radius * radius;
}

class IconPainter {
 public:
  IconPainter(Canvas& canvas, int x, int y, int size)
      : canvas_(canvas), x_(x), y_(y), size_(size), scale_(size / kGrid) {
    stroke_ = static_cast<int>(std::lround(size / 17.0f));
    if (stroke_ < 2) stroke_ = 2;
  }

  void sun(float cx, float cy, float radius) {
    const float x = snapCentre(x_ + cx * scale_);
    const float y = snapCentre(y_ + cy * scale_);
    const float outer = std::round(radius * scale_) + (stroke_ % 2 ? 0.5f : 0);
    for (int py = y_; py < y_ + size_; ++py) {
      for (int px = x_; px < x_ + size_; ++px) {
        const Point p = {px + 0.5f, py + 0.5f};
        if (inCircle(p, x, y, outer) && !inCircle(p, x, y, outer - stroke_)) {
          canvas_.setPixel(px, py, true);
        }
      }
    }
    const float from = outer + 2.6f * scale_ + stroke_ / 2.0f;
    const float to = from + 3.2f * scale_;
    for (int i = 0; i < 8; ++i) {
      const float angle = i * static_cast<float>(M_PI) / 4;
      const float c = std::cos(angle);
      const float s = std::sin(angle);
      canvas_.drawLine(x + c * from, y + s * from, x + c * to, y + s * to, stroke_);
    }
  }

  // Solid crescent, open to the upper right
  void moon(float cx, float cy, float radius) {
    fill([=](Point p) {
      return inCircle(p, cx, cy, radius) &&
             !inCircle(p, cx + radius * 0.5f, cy - radius * 0.35f, radius * 0.82f);
    });
  }

  // Clears a gap around itself, so that it stands out from what is behind.
  void cloud(float left, float top, float scale = 1) {
    // Unscaled: 40 wide, 30 high
    const float bottom = (std::round((top + 30 * scale) * scale_)) / scale_;
    const auto inside = [=](Point p) {
      const Point q = {(p.x - left) / scale, 30 + (p.y - bottom) / scale};
      return inCircle(q, 9.5f, 20.5f, 9.5f) || inCircle(q, 20, 12, 12) ||
             inCircle(q, 31.5f, 21.5f, 8.5f) ||
             (q.x > 9.5f && q.x < 31.5f && q.y > 15 && q.y < 30);
    };
    const float stroke = stroke_ / scale_;
    fill([=](Point p) { return anyAround(p, stroke * 0.8f, inside); }, false);
    fill([=](Point p) { return inside(p) && !allAround(p, stroke, inside); });
  }

  // Slanted lines look thinner than the cloud's outline, so they are a little wider.
  void drop(float x0, float y0, float x1, float y1) {
    canvas_.drawLine(x_ + x0 * scale_, y_ + y0 * scale_, x_ + x1 * scale_, y_ + y1 * scale_,
                     stroke_ + 0.7f);
  }

  void horizontalLine(float x0, float x1, float y) {
    const float snapped = snapCentre(y_ + y * scale_);
    canvas_.drawLine(x_ + x0 * scale_, snapped, x_ + x1 * scale_, snapped, stroke_);
  }

  void flake(float cx, float cy, float radius) {
    const float x = snapCentre(x_ + cx * scale_);
    const float y = snapCentre(y_ + cy * scale_);
    const float width = stroke_ > 3 ? stroke_ - 1 : stroke_ * 0.75f;
    for (int i = 0; i < 3; ++i) {
      const float angle = (i * 60 + 90) * static_cast<float>(M_PI) / 180;
      const float dx = std::cos(angle) * radius * scale_;
      const float dy = std::sin(angle) * radius * scale_;
      canvas_.drawLine(x - dx, y - dy, x + dx, y + dy, width);
    }
  }

  void bolt(float left, float top) {
    static constexpr Point kShape[] = {{10, 0}, {0, 13}, {7, 13}, {3, 23}, {17, 9}, {10, 9}, {16, 0}};
    constexpr int kCount = sizeof(kShape) / sizeof(kShape[0]);
    const auto inside = [=](Point p) {
      const Point q = {p.x - left, p.y - top};
      bool in = false;
      for (int i = 0, j = kCount - 1; i < kCount; j = i++) {
        const Point a = kShape[i];
        const Point b = kShape[j];
        if ((a.y > q.y) != (b.y > q.y) &&
            q.x < (b.x - a.x) * (q.y - a.y) / (b.y - a.y) + a.x) {
          in = !in;
        }
      }
      return in;
    };
    const float gap = stroke_ * 0.8f / scale_;
    fill([=](Point p) { return anyAround(p, gap, inside); }, false);
    fill(inside);
  }

 private:
  // Centre position that makes a stroke cover whole pixels
  float snapCentre(float v) const { return stroke_ % 2 ? std::floor(v) + 0.5f : std::round(v); }

  template <typename Shape>
  static int countAround(Point p, float distance, const Shape& shape) {
    static constexpr float kC = 0.9239f, kS = 0.3827f, kD = 0.7071f;
    static constexpr Point kRing[16] = {{1, 0},     {kC, kS},   {kD, kD},   {kS, kC},
                                        {0, 1},     {-kS, kC},  {-kD, kD},  {-kC, kS},
                                        {-1, 0},    {-kC, -kS}, {-kD, -kD}, {-kS, -kC},
                                        {0, -1},    {kS, -kC},  {kD, -kD},  {kC, -kS}};
    int count = 0;
    for (const Point& d : kRing) count += shape({p.x + d.x * distance, p.y + d.y * distance});
    return count;
  }
  template <typename Shape>
  static bool allAround(Point p, float distance, const Shape& shape) {
    return countAround(p, distance, shape) == 16;
  }
  template <typename Shape>
  static bool anyAround(Point p, float distance, const Shape& shape) {
    return shape(p) || countAround(p, distance, shape) > 0;
  }

  // Shape: function from grid coordinates to "inside"
  template <typename Shape>
  void fill(const Shape& shape, bool black = true) {
    for (int py = 0; py < size_; ++py) {
      for (int px = 0; px < size_; ++px) {
        if (shape({(px + 0.5f) / scale_, (py + 0.5f) / scale_})) {
          canvas_.setPixel(x_ + px, y_ + py, black);
        }
      }
    }
  }

  Canvas& canvas_;
  int x_;
  int y_;
  int size_;
  float scale_;
  int stroke_;
};

}  // namespace

void drawIcon(Canvas& canvas, Icon icon, int x, int y, int size) {
  IconPainter paint(canvas, x, y, size);
  switch (icon) {
    case Icon::Clear:
      paint.sun(24, 24, 10.5f);
      break;
    case Icon::ClearNight:
      paint.moon(24, 24, 18);
      break;
    case Icon::PartlyCloudy:
      paint.sun(29, 18, 8);
      paint.cloud(1, 15, 0.95f);
      break;
    case Icon::PartlyCloudyNight:
      paint.moon(32, 15, 13);
      paint.cloud(1, 15, 0.95f);
      break;
    case Icon::Overcast:
      paint.cloud(2, 8, 1.1f);
      break;
    case Icon::Fog:
      paint.cloud(4, 0);
      paint.horizontalLine(8, 44, 36.5f);
      paint.horizontalLine(4, 38, 44);
      break;
    case Icon::Drizzle:
      paint.cloud(4, 0);
      paint.drop(13, 35.5f, 12, 38);
      paint.drop(25, 35.5f, 24, 38);
      paint.drop(37, 35.5f, 36, 38);
      paint.drop(18, 43, 17, 45.5f);
      paint.drop(30, 43, 29, 45.5f);
      break;
    case Icon::Rain:
      paint.cloud(4, 0);
      paint.drop(15, 35, 10.5f, 45.5f);
      paint.drop(26, 35, 21.5f, 45.5f);
      paint.drop(37, 35, 32.5f, 45.5f);
      break;
    case Icon::HeavyRain:
      paint.cloud(4, 0);
      for (int i = 0; i < 5; ++i) paint.drop(10 + i * 7.5f, 35, 5.5f + i * 7.5f, 45.5f);
      break;
    case Icon::Showers:
    case Icon::ShowersNight:
      if (icon == Icon::Showers) {
        paint.sun(31, 17, 7);
      } else {
        paint.moon(34, 12, 11);
      }
      paint.cloud(1, 9, 0.85f);
      paint.drop(12, 38, 8.6f, 46);
      paint.drop(21, 38, 17.6f, 46);
      paint.drop(30, 38, 26.6f, 46);
      break;
    case Icon::FreezingRain:
      paint.cloud(4, 0);
      paint.drop(14, 35, 9.5f, 45.5f);
      paint.drop(23, 35, 18.5f, 45.5f);
      paint.flake(35, 40, 6.5f);
      break;
    case Icon::Snow:
      paint.cloud(4, 0);
      paint.flake(14, 40, 6.5f);
      paint.flake(34, 40, 6.5f);
      break;
    case Icon::HeavySnow:
      paint.cloud(4, 0);
      paint.flake(8, 39, 5.5f);
      paint.flake(24, 41, 5.5f);
      paint.flake(40, 39, 5.5f);
      break;
    case Icon::Thunder:
      paint.cloud(4, 0);
      paint.bolt(15, 24.5f);
      break;
    case Icon::Hail:
      paint.cloud(4, 0);
      paint.bolt(15, 24.5f);
      for (int i = 0; i < 2; ++i) {
        paint.drop(7 + i * 32, 37, 7 + i * 32, 37.2f);
        paint.drop(6 + i * 32, 44.5f, 6 + i * 32, 44.7f);
      }
      break;
  }
  canvas.reportBox({x, y, x + size, y + size});
}
