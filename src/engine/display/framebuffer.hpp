// Pingus - A free Lemmings clone
// Copyright (C) 2008 Ingo Ruhnke <grumbel@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_FRAMEBUFFER_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_FRAMEBUFFER_HPP

#include <SDL3/SDL.h>
#include <cstddef>
#include <vector>

#include <geom/point.hpp>
#include <geom/size.hpp>
#include <geom/rect.hpp>

#include "engine/display/framebuffer_surface.hpp"
#include "engine/display/ui_scale.hpp"
#include "math/color.hpp"

namespace pingus {

class Surface;

/** One blit from a shared FramebufferSurface (both rectangles in pixels). */
struct SurfaceBlit
{
  geom::irect  srcrect;
  geom::irect  dstrect;
};

class Framebuffer
{
public:
  Framebuffer() {}
  virtual ~Framebuffer() {}

  virtual FramebufferSurface create_surface(Surface const& surface) =0;

  virtual Surface make_screenshot() const =0;

  /** @return true on success. Must not throw on failure (R36S builds may lack working exceptions). */
  virtual bool set_video_mode(geom::isize const& size, bool fullscreen, bool resizable) =0;
  virtual bool is_fullscreen() const =0;
  virtual bool is_resizable() const =0;
  virtual bool has_grab() const { return false; }
  virtual void flip() =0;

  UIScale scale() const { return m_scale; }
  void set_scale(UIScale scale) { m_scale = scale; }

  void push_cliprect(geom::irect const& rect) { push_cliprect_pixels(m_scale.to_pixels(rect)); }
  virtual void pop_cliprect() =0;

  void draw_surface(FramebufferSurface const& src, geom::irect const& srcrect, geom::ipoint const& pos)
  {
    SurfaceBlit const blit{srcrect, m_scale.to_pixels(geom::irect(pos, srcrect.size()))};
    draw_surface_blits(src, &blit, 1);
  }

  void draw_line(geom::ipoint const& a, geom::ipoint const& b, Color const& color)
  {
    draw_line_pixels(m_scale.to_pixels(a), m_scale.to_pixels(b), color);
  }

  void draw_rect(geom::irect const& rect, Color const& color)
  {
    draw_rect_pixels(m_scale.to_pixels(rect), color);
  }

  void fill_rect(geom::irect const& rect, Color const& color)
  {
    fill_rect_pixels(m_scale.to_pixels(rect), color);
  }

  /** Backends always operate in pixels. Glyphs can be rasterized at native resolution. */
  virtual void draw_surface_blits(FramebufferSurface const& src,
                                  SurfaceBlit const* blits, std::size_t count) =0;
  virtual void push_cliprect_pixels(geom::irect const&) =0;
  virtual void draw_line_pixels(geom::ipoint const& a, geom::ipoint const& b, Color const& color) =0;
  virtual void draw_rect_pixels(geom::irect const& rect, Color const& color) =0;
  virtual void fill_rect_pixels(geom::irect const& rect, Color const& color) =0;
  virtual geom::isize get_size() const =0;

private:
  UIScale m_scale;
};

} // namespace pingus

#endif

/* EOF */
