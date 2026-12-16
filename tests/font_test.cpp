// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "engine/display/font_description.hpp"
#include "engine/display/null_framebuffer.hpp"
#include "pingus/path_manager.hpp"
#include "pingus/resource.hpp"
#include "pingus/string_format.hpp"

using namespace pingus;

namespace {

class FontTest : public ::testing::Test
{
protected:
  static void SetUpTestSuite()
  {
    g_path_manager.set_path("data/");
  }

  class Recorder : public NullFramebuffer
  {
  public:
    std::vector<Surface> surfaces;
    std::vector<SurfaceBlit> glyphs;
    std::vector<FramebufferSurface> batches;

    FramebufferSurface create_surface(Surface const& surface) override
    {
      surfaces.push_back(surface);
      return NullFramebuffer::create_surface(surface);
    }

    void draw_surface_blits(FramebufferSurface const& src,
                            SurfaceBlit const* blits, std::size_t count) override
    {
      batches.push_back(src);
      glyphs.insert(glyphs.end(), blits, blits + count);
    }
  };

  Recorder fb;
};

TEST_F(FontTest, kerning_and_line_alignment)
{
  Font font = Resource::load_font("fonts/chalk-20px");
  EXPECT_EQ(font.get_height(), 20);
  EXPECT_LT(font.get_width("To"), font.get_width('T') + font.get_width('o'));
  EXPECT_FLOAT_EQ(font.get_width("To\no"), font.get_width("To"));

  font.render(geom::origin::TOP_RIGHT, 100, 0, "To\no", fb);
  ASSERT_EQ(fb.glyphs.size(), 3u);
  EXPECT_EQ(fb.glyphs[2].dstrect.top() - fb.glyphs[1].dstrect.top(), 28);
  EXPECT_NEAR(fb.glyphs[2].dstrect.left(), fb.glyphs[1].dstrect.left(), 1);
  EXPECT_EQ(fb.batches.size(), 2u);
  EXPECT_EQ(fb.surfaces.size(), 1u);
}

TEST_F(FontTest, fit_text_inside_scaled_anchor)
{
  Font font = Resource::load_font("fonts/chalk-40px");
  std::string const title = "Graben und schweben, bloss nicht fallen und zerquetschen";
  ASSERT_GT(font.get_width(title), 800);
  fb.set_scale(UIScale(200, {1600, 1200}));
  font.render_fitted(geom::origin::TOP_CENTER, {400, 70}, {620, 48}, title, fb);
  ASSERT_FALSE(fb.glyphs.empty());
  for (auto const& glyph : fb.glyphs)
  {
    EXPECT_GE(glyph.dstrect.left(), 180);
    EXPECT_LE(glyph.dstrect.right(), 1420);
    EXPECT_GE(glyph.dstrect.top(), 140);
    EXPECT_LE(glyph.dstrect.bottom(), 236);
  }
  EXPECT_DOUBLE_EQ(fb.transform().factor(), 2.0);
  EXPECT_EQ(fb.transform().to_pixels(geom::ipoint(5, 6)), geom::ipoint(10, 12));
}

TEST_F(FontTest, multiline_wrapping)
{
  Font font = Resource::load_font("fonts/chalk-20px");
  EXPECT_EQ(font.get_size("A\nB\nC").height(), 76);
  int const width = font.get_size("Hallo").width();
  EXPECT_EQ(StringFormat::break_line("Hallo Hallo\n\nHallo", width, font),
            "Hallo\nHallo\n\nHallo");
  EXPECT_EQ(StringFormat::break_line(" Hallo   \nHallo  ", width, font), "Hallo\nHallo");
  EXPECT_EQ(StringFormat::break_line("處處處", 40, font), "處處\n處");
  EXPECT_EQ(StringFormat::break_line("ääää", font.get_size("ää").width(), font),
            "ää\nää");
  EXPECT_EQ(StringFormat::break_line("A", 1, font), "A");
  EXPECT_EQ(StringFormat::break_line("", 100, font), "");
}

TEST_F(FontTest, standalone_truetype_scales_with_size)
{
  FontDescription desc(Pathname("images/fonts/chalk-20px.font"));
  desc.images.clear();
  Font small(desc);
  desc.size *= 2;
  Font large(desc);
  EXPECT_EQ(small.get_width("處"), 0);
  EXPECT_GT(small.get_width("Ω"), 0);
  EXPECT_GT(small.get_width("Ж"), 0);
  EXPECT_FLOAT_EQ(large.get_width("To"), 2 * small.get_width("To"));
  large.render(0, 0, "ΩЖ", fb);
  ASSERT_EQ(fb.glyphs.size(), 2u);
  EXPECT_FALSE(fb.glyphs.front().srcrect.is_empty());
  EXPECT_FALSE(fb.glyphs.back().srcrect.is_empty());
}

TEST_F(FontTest, mixed_bitmap_and_truetype)
{
  Font font = Resource::load_font("fonts/chalk-20px");
  EXPECT_FLOAT_EQ(font.get_width("處"), 20);
  EXPECT_FLOAT_EQ(font.get_width("A處A"), 2 * font.get_width('A') + 20);
  font.render(0, 0, "A處A", fb);
  ASSERT_EQ(fb.batches.size(), 3u);
  EXPECT_EQ(fb.surfaces.size(), 2u);
  EXPECT_EQ(fb.batches.front(), fb.batches.back());
  EXPECT_NE(fb.batches.front(), fb.batches[1]);
}

TEST_F(FontTest, editor_text_fits_light_controls)
{
  Font font = Resource::load_font("fonts/editor");
  font.render(0, 0, "Ag處", fb);
  ASSERT_EQ(fb.glyphs.size(), 3u);
  ASSERT_EQ(fb.surfaces.size(), 2u);
  for (auto const& glyph : fb.glyphs)
  {
    EXPECT_GE(glyph.dstrect.top(), 0);
    EXPECT_LE(glyph.dstrect.bottom(), font.get_height());
  }

  auto const& rect = fb.glyphs.front().srcrect;
  bool black = false;
  for (int y = rect.top(); y < rect.bottom(); ++y)
    for (int x = rect.left(); x < rect.right(); ++x)
    {
      Color const pixel = fb.surfaces.front().get_pixel(x, y);
      black |= pixel.r == 0 && pixel.g == 0 && pixel.b == 0 && pixel.a > 128;
    }
  EXPECT_TRUE(black);
}

TEST_F(FontTest, scaling_rasterizes_truetype_and_enlarges_bitmap_fallbacks)
{
  Font font = Resource::load_font("fonts/chalk-20px");
  auto const size = font.get_size("A處");
  font.render(10, 10, "A處", fb);
  fb.set_scale(UIScale(200, geom::isize(3840, 2160)));
  font.render(10, 10, "A處", fb);
  EXPECT_EQ(size, font.get_size("A處"));
  ASSERT_EQ(fb.glyphs.size(), 4u);
  auto const& letter = fb.glyphs[2];
  EXPECT_GT(letter.srcrect.height(), fb.glyphs[0].srcrect.height());
  EXPECT_EQ(letter.srcrect.size(), letter.dstrect.size());
  EXPECT_NEAR(letter.dstrect.left(), 2 * fb.glyphs[0].dstrect.left(), 1);
  auto const& fallback = fb.glyphs[3];
  EXPECT_EQ(fallback.srcrect, fb.glyphs[1].srcrect);
  EXPECT_EQ(fallback.dstrect.height(), 2 * fallback.srcrect.height());
}

TEST_F(FontTest, outlined_tabular_digits_share_the_atlas)
{
  Font font = Resource::load_font("fonts/pingus-small-20px");
  Font clock = font.with_tabular_digits();
  EXPECT_NE(font.get_width('1'), font.get_width('8'));
  EXPECT_EQ(clock.get_width('1'), clock.get_width('8'));
  EXPECT_FLOAT_EQ(clock.get_width("11:11"), clock.get_width("08:59"));
  font.render(0, 0, "8", fb);
  clock.render(0, 0, "12:34", fb);
  ASSERT_EQ(fb.surfaces.size(), 1u);
  ASSERT_EQ(fb.glyphs.size(), 6u);

  auto const& rect = fb.glyphs.front().srcrect;
  bool green = false;
  bool black = false;
  for (int y = rect.top(); y < rect.bottom(); ++y)
    for (int x = rect.left(); x < rect.right(); ++x)
    {
      Color const pixel = fb.surfaces.front().get_pixel(x, y);
      green |= pixel.g > 200 && pixel.r == 0 && pixel.b == 0 && pixel.a > 200;
      black |= pixel.g == 0 && pixel.a > 128;
    }
  EXPECT_TRUE(green);
  EXPECT_TRUE(black);
}

} // namespace
