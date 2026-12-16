// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#define STB_RECT_PACK_IMPLEMENTATION
#include <stb_rect_pack.h>

#define STB_TRUETYPE_IMPLEMENTATION
#include "engine/display/truetype_font.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

#include "engine/display/font_description.hpp"
#include "util/system.hpp"

namespace pingus {

TrueTypeFont::TrueTypeFont(FontDescription const& desc) :
  m_data(System::read_file(desc.truetype.get_sys_path())),
  m_size(desc.size),
  m_color(desc.color),
  m_outline(desc.outline)
{
  if (m_size <= 0 || m_data.size() < 12 ||
      !stbtt_InitFont(&m_info, reinterpret_cast<unsigned char const*>(m_data.data()), 0))
  {
    throw std::runtime_error(std::format("Cannot load TrueType font {} at {} px", desc.truetype, m_size));
  }
  m_scale = stbtt_ScaleForMappingEmToPixels(&m_info, static_cast<float>(m_size));
}

int
TrueTypeFont::glyph_index(uint32_t codepoint) const
{
  return codepoint <= 0x10ffff ? stbtt_FindGlyphIndex(&m_info, static_cast<int>(codepoint)) : 0;
}

float
TrueTypeFont::advance(int glyph) const
{
  int width;
  stbtt_GetGlyphHMetrics(&m_info, glyph, &width, nullptr);
  return m_scale * static_cast<float>(width);
}

float
TrueTypeFont::kerning(int left, int right) const
{
  return m_scale * static_cast<float>(stbtt_GetGlyphKernAdvance(&m_info, left, right));
}

TrueTypeFont::Page
TrueTypeFont::make_page(Framebuffer& fb, int first) const
{
  Page page;
  // Leave one transparent pixel between glyphs, plus room for both outlines.
  int const border = m_outline ? m_raster_scale.pixels(1) : 0;
  int const padding = 2 * border + 1;
  float const em = static_cast<float>(m_size) * m_raster_scale.factor();
  std::vector<uint8_t> mask;
  int side = 128;
  for (;; side *= 2)
  {
    if (side > 2048)
      throw std::runtime_error(std::format("TrueType atlas too large at {} px", m_size));

    mask.resize(side * side);
    stbtt_pack_context pack;
    if (!stbtt_PackBegin(&pack, mask.data(), side, side, side, padding, nullptr))
      throw std::runtime_error("Cannot allocate TrueType atlas");

    // Negative size selects pixels per em, matching the layout metrics.
    int const packed = stbtt_PackFontRange(&pack, m_info.data, 0, STBTT_POINT_SIZE(em),
                                           first, page_size, page.glyphs.data());
    stbtt_PackEnd(&pack);
    if (packed)
      break;
  }

  Surface surface(side, side);
  if (!surface)
    throw std::runtime_error(std::format("Cannot create TrueType surface: {}", SDL_GetError()));

  for (int y = 0; y < side; ++y)
  {
    uint8_t* pixel = surface.get_data() + y * surface.get_pitch();
    for (int x = 0; x < side; ++x, pixel += 4)
    {
      int const coverage = mask[y * side + x];
      int alpha = coverage;
      if (border && coverage < 255 && x >= border && y >= border &&
          x + border < side && y + border < side)
      {
        // Dilate the coverage by one logical pixel for a black border. Store
        // straight alpha so the antialiased fill blends into the border.
        for (int dy = -border; dy <= border; ++dy)
          for (int dx = -border; dx <= border; ++dx)
            alpha = std::max<int>(alpha, mask[(y + dy) * side + x + dx]);
      }
      pixel[0] = alpha ? m_color.r * coverage / alpha : m_color.r;
      pixel[1] = alpha ? m_color.g * coverage / alpha : m_color.g;
      pixel[2] = alpha ? m_color.b * coverage / alpha : m_color.b;
      pixel[3] = m_color.a * alpha / 255;
    }
  }
  page.texture = fb.create_surface(surface);
  return page;
}

FramebufferSurface const&
TrueTypeFont::get_blit(Framebuffer& fb, uint32_t codepoint,
                       geom::ipoint const& pen, SurfaceBlit& blit)
{
  if (m_raster_scale.percent() != fb.scale().percent())
  {
    m_pages.clear();
    m_raster_scale = fb.scale();
  }

  int const first = static_cast<int>(codepoint / page_size) * page_size;
  auto it = m_pages.find(first);
  if (it == m_pages.end())
    it = m_pages.emplace(first, make_page(fb, first)).first;

  auto const& glyph = it->second.glyphs[codepoint % page_size];
  int const border = m_outline && glyph.x1 > glyph.x0 ? m_raster_scale.pixels(1) : 0;
  blit.srcrect = geom::irect(glyph.x0 - border, glyph.y0 - border,
                             glyph.x1 + border, glyph.y1 + border);
  geom::ipoint const pos(static_cast<int>(glyph.xoff) - border,
                         static_cast<int>(glyph.yoff) - border);
  // Keep the native UI atlas cached when a camera zooms world text.
  PixelTransform const transform(fb.transform().factor() / m_raster_scale.factor(), pen);
  blit.dstrect = transform.to_pixels(geom::irect(pos, blit.srcrect.size()));
  return it->second.texture;
}

} // namespace pingus
