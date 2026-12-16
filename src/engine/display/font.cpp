// SPDX-FileCopyrightText: 2005–2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine/display/font.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <unordered_map>

#include <logmich/log.hpp>
#include <strut/split.hpp>
#include <strut/utf8.hpp>

#include "engine/display/font_description.hpp"
#include "engine/display/truetype_font.hpp"

namespace pingus {

class FontImpl
{
public:
  struct Bitmap
  {
    Pathname path;
    FramebufferSurface texture;
  };

  struct Glyph
  {
    int index;
    float advance;
    GlyphDescription const* bitmap;
  };

  std::optional<TrueTypeFont> truetype;
  std::vector<Bitmap> images;
  std::unordered_map<uint32_t, GlyphDescription> glyphs;
  float const char_spacing;
  float const vertical_spacing;
  int const size;
  int const baseline;

  explicit FontImpl(FontDescription const& desc) :
    char_spacing(desc.char_spacing),
    vertical_spacing(static_cast<float>(desc.size) * desc.vertical_spacing),
    size(desc.size),
    baseline(desc.size + desc.baseline_offset)
  {
    if (!desc.truetype.empty())
      truetype.emplace(desc);

    // Keep only the mapping until a missing character needs its bitmap.
    for (auto const& image : desc.images)
    {
      int const index = static_cast<int>(images.size());
      images.push_back({image.pathname, {}});
      for (auto const& glyph : image.glyphs)
      {
        auto [it, inserted] = glyphs.emplace(glyph.unicode, glyph);
        if (inserted)
          it->second.image = index;
        else
          log_warn("unicode collision on {}", glyph.unicode);
      }
    }
  }

  Glyph lookup(uint32_t codepoint) const
  {
    if (truetype)
    {
      int const index = truetype->glyph_index(codepoint);
      if (index)
        return {index, truetype->advance(index), nullptr};
    }
    auto it = glyphs.find(codepoint);
    if (it != glyphs.end())
      return {0, static_cast<float>(it->second.advance), &it->second};

    return {};
  }

  // Measuring and drawing must agree on kerning, fallback and tabular digits.
  template<typename Emit>
  float layout_line(std::string_view text, float digit_width, Emit emit) const
  {
    float x = 0;
    int previous = 0;
    strut::utf8::iterator i(text);
    while (i.next())
    {
      uint32_t const c = *i;
      Glyph const glyph = lookup(c);
      bool const tabular = digit_width > 0 && c >= '0' && c <= '9';
      if (previous && glyph.index && !tabular)
        x += truetype->kerning(previous, glyph.index);
      previous = tabular ? 0 : glyph.index;

      if (glyph.index || glyph.bitmap)
      {
        float const advance = tabular ? digit_width : glyph.advance;
        emit(c, glyph.bitmap, x + (advance - glyph.advance) / 2);
        if (advance != 0)
          x += advance + char_spacing;
      }
    }
    return x;
  }

  float line_width(std::string_view text, float digit_width) const
  {
    return layout_line(text, digit_width, [](uint32_t, GlyphDescription const*, float) {});
  }

  void render_line(geom::origin origin, int x, int y, std::string_view text,
                   float digit_width, Framebuffer& fb)
  {
    if (text.empty()) return;

    geom::isize const extent(static_cast<int>(line_width(text, digit_width)), size);
    geom::ipoint const baseline = geom::ipoint(x, y) + geom::anchor_offset(extent, origin);

    // Batch consecutive glyphs that share a texture into one draw call.
    // On GLES/Mali (R36S), one-draw-per-glyph made chalk-heavy menus unusable.
    std::vector<SurfaceBlit> blits;
    blits.reserve(text.size());
    FramebufferSurface current;

    auto flush = [&]() {
      if (!blits.empty())
      {
        fb.draw_surface_blits(current, blits.data(), blits.size());
        blits.clear();
      }
    };

    layout_line(text, digit_width, [&](uint32_t c, GlyphDescription const* bitmap, float dx) {
      SurfaceBlit blit;
      FramebufferSurface const* texture;
      if (bitmap)
      {
        auto& image = images[bitmap->image];
        if (!image.texture)
          image.texture = fb.create_surface(Surface(image.path));
        texture = &image.texture;
        blit.srcrect = bitmap->rect;
        auto const pos = baseline + geom::ioffset(static_cast<int>(std::round(dx)), 0)
                                  + geom::ioffset(bitmap->offset.as_vec());
        blit.dstrect = fb.transform().to_pixels(geom::irect(pos, blit.srcrect.size()));
      }
      else
      {
        auto const pen = fb.transform().to_pixels(baseline) + geom::ioffset(fb.transform().pixels(dx), 0);
        texture = &truetype->get_blit(fb, c, pen, blit);
      }
      if (blit.srcrect.is_empty()) return;
      if (current != *texture)
      {
        flush();
        current = *texture;
      }
      blits.push_back(blit);
    });
    flush();
  }
};

Font::Font() = default;

Font::Font(FontDescription const& desc) :
  impl(std::make_shared<FontImpl>(desc))
{
}

Font
Font::with_tabular_digits() const
{
  // Flipper's tabular forms center each digit on the widest advance.
  Font result = *this;
  for (uint32_t c = '0'; c <= '9'; ++c)
    result.digit_width = std::max(result.digit_width, get_width(c));
  return result;
}

void
Font::render(int x, int y, std::string const& text, Framebuffer& fb)
{
  render(geom::origin::TOP_LEFT, x, y, text, fb);
}

void
Font::render(geom::origin origin, int x, int y, std::string const& text, Framebuffer& fb)
{
  if (!impl) return;
  float baseline = static_cast<float>(y + impl->baseline);
  for (auto line : strut::splitter(text, '\n'))
  {
    impl->render_line(origin, x, static_cast<int>(baseline), line, digit_width, fb);
    baseline += impl->vertical_spacing;
  }
}

void
Font::render_fitted(geom::origin origin, geom::ipoint const& pos, geom::isize const& bounds,
                    std::string const& text, Framebuffer& fb)
{
  if (!impl || text.empty() || bounds.width() <= 0 || bounds.height() <= 0) return;

  auto const size = get_size(text);
  if (size.width() <= bounds.width() && size.height() <= bounds.height())
  {
    render(origin, pos.x(), pos.y(), text, fb);
    return;
  }

  double const scale = std::min(static_cast<double>(bounds.width()) / std::max(1, size.width()),
                                static_cast<double>(bounds.height()) / std::max(1, size.height()));
  struct Restore
  {
    Framebuffer& target;
    PixelTransform transform;
    ~Restore() { target.set_transform(transform); }
  } restore{fb, fb.transform()};

  auto const& parent = restore.transform;
  fb.set_transform(PixelTransform(parent.factor() * scale, parent.to_pixels(pos)));
  render(origin, 0, 0, text, fb);
}

int
Font::get_height() const
{
  return impl ? impl->size : 0;
}

float
Font::get_width(uint32_t unicode) const
{
  if (digit_width > 0 && unicode >= '0' && unicode <= '9')
    return digit_width;
  return impl ? impl->lookup(unicode).advance : 0;
}

float
Font::get_width(std::string const& text) const
{
  if (!impl) return 0;
  float width = 0;
  for (auto line : strut::splitter(text, '\n'))
    width = std::max(width, impl->line_width(line, digit_width));
  return width;
}

geom::isize
Font::get_size(std::string const& str) const
{
  if (!impl) return {};
  auto const breaks = std::count(str.begin(), str.end(), '\n');
  return geom::isize(static_cast<int>(std::ceil(get_width(str))),
                     get_height() + static_cast<int>(std::ceil(static_cast<float>(breaks) * impl->vertical_spacing)));
}

geom::irect
Font::bounding_rect(int x, int y, std::string const& str) const
{
  return geom::irect(geom::ipoint(x, y), get_size(str));
}

} // namespace pingus
