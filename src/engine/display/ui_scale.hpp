// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_UI_SCALE_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_UI_SCALE_HPP

#include <algorithm>

#include "engine/display/pixel_transform.hpp"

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

  int pixels(float value) const { return PixelTransform(factor()).pixels(value); }

  geom::ipoint to_logical(geom::ipoint const& p) const
  {
    return PixelTransform(factor()).to_logical(p);
  }

  geom::ipoint to_pixels(geom::ipoint const& p) const
  {
    return PixelTransform(factor()).to_pixels(p);
  }

  geom::irect to_pixels(geom::irect const& rect) const
  {
    return PixelTransform(factor()).to_pixels(rect);
  }

private:
  int m_percent = minimum;
};

} // namespace pingus

#endif
