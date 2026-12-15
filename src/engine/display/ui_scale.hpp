// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_UI_SCALE_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_UI_SCALE_HPP

#include <algorithm>
#include <cmath>

#include <geom/rect.hpp>

namespace pingus {

/** Conversion between logical UI coordinates and framebuffer pixels. */
class UIScale
{
public:
  static constexpr int minimum = 100;
  static constexpr int maximum = 300;
  static constexpr int step = 25;

  static bool valid(int percent)
  {
    return percent >= minimum && percent <= maximum && percent % step == 0;
  }

  UIScale() = default;

  // Leave room for the original 800x600 menus. Smaller windows keep
  // their existing layout at 100%.
  UIScale(int requested, geom::isize const& pixels)
  {
    int const limit = std::min(pixels.width() * 100 / 800, pixels.height() * 100 / 600);
    if (valid(requested))
      m_percent = std::clamp(limit / step * step, minimum, requested);
  }

  int percent() const { return m_percent; }
  float factor() const { return static_cast<float>(m_percent) / 100.0f; }

  geom::isize logical_size(geom::isize const& pixels) const
  {
    // Round up so that backgrounds cover the last partial unit.
    return {(pixels.width() * 100 + m_percent - 1) / m_percent,
            (pixels.height() * 100 + m_percent - 1) / m_percent};
  }

  int pixels(float value) const { return static_cast<int>(std::round(value * factor())); }

  geom::ipoint to_logical(geom::ipoint const& p) const
  {
    // Invert the rounded edges. A pixel whose center lands exactly
    // on a positive boundary belongs to the preceding unit.
    auto unit = [this](int pixel) {
      return static_cast<int>(std::ceil((static_cast<float>(pixel) + 0.5f) / factor())) - 1;
    };
    return {unit(p.x()), unit(p.y())};
  }

  geom::ipoint to_pixels(geom::ipoint const& p) const
  {
    return {pixels(static_cast<float>(p.x())), pixels(static_cast<float>(p.y()))};
  }

  geom::irect to_pixels(geom::irect const& rect) const
  {
    // Round shared edges identically, including at fractional scales.
    if (m_percent == minimum) return rect;
    return {to_pixels(rect.topleft()), to_pixels(rect.bottomright())};
  }

private:
  int m_percent = minimum;
};

} // namespace pingus

#endif
