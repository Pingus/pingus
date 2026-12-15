// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_TRUETYPE_FONT_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_TRUETYPE_FONT_HPP

#include <array>
#include <string>
#include <unordered_map>

#include <stb_truetype.h>

#include "engine/display/framebuffer.hpp"

namespace pingus {

class FontDescription;

/** A trusted game-data font. Pack one block of Unicode at a time so that
    rendering Latin text doesn't allocate textures for every script. */
class TrueTypeFont
{
public:
  explicit TrueTypeFont(FontDescription const& desc);
  TrueTypeFont(TrueTypeFont const&) = delete;
  TrueTypeFont& operator=(TrueTypeFont const&) = delete;

  int glyph_index(uint32_t codepoint) const;
  float advance(int glyph) const;
  float kerning(int left, int right) const;

  FramebufferSurface const& get_blit(Framebuffer& fb, uint32_t codepoint,
                                     geom::ipoint const& pen, SurfaceBlit& blit);

private:
  static constexpr int page_size = 128;
  struct Page
  {
    std::array<stbtt_packedchar, page_size> glyphs{};
    FramebufferSurface texture;
  };

  Page make_page(Framebuffer& fb, int first) const;

  std::string const m_data; // stbtt_fontinfo points into this buffer
  stbtt_fontinfo m_info{};
  int const m_size;
  Color const m_color;
  bool const m_outline;
  float m_scale;
  UIScale m_raster_scale;
  std::unordered_map<int, Page> m_pages;
};

} // namespace pingus

#endif
