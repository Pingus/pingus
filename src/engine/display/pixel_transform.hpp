// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_PIXEL_TRANSFORM_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_PIXEL_TRANSFORM_HPP

#include <cmath>

#include <geom/rect.hpp>

namespace pingus {

/** Uniform scale and translation, with shared edges rounded identically. */
class PixelTransform
{
public:
  explicit PixelTransform(double factor = 1.0, geom::ipoint origin = {}, geom::ipoint base = {}) :
    m_factor(factor), m_origin(origin), m_base(base)
  {}

  double factor() const { return m_factor; }
  int pixels(double value) const { return static_cast<int>(std::floor(value * m_factor + 0.5)); }

  geom::ipoint to_pixels(geom::ipoint const& p) const
  {
    return m_origin + geom::ioffset(pixels(p.x() + m_base.x()), pixels(p.y() + m_base.y()));
  }

  geom::irect to_pixels(geom::irect const& rect) const
  {
    return {to_pixels(rect.topleft()), to_pixels(rect.bottomright())};
  }

  geom::ipoint to_logical(geom::ipoint const& p) const
  {
    // Invert the rounded edges. A pixel center exactly on a boundary
    // belongs to the preceding unit.
    auto unit = [this](int pixel) {
      return static_cast<int>(std::ceil((pixel + 0.5) / m_factor)) - 1;
    };
    auto const offset = p - m_origin;
    return {unit(offset.x()) - m_base.x(), unit(offset.y()) - m_base.y()};
  }

private:
  double m_factor;
  geom::ipoint m_origin;
  geom::ipoint m_base;
};

} // namespace pingus

#endif
