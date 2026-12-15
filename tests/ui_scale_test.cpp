// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "engine/display/null_framebuffer.hpp"
#include "pingus/options.hpp"
#include "util/reader.hpp"

using namespace pingus;

TEST(UIScaleTest, fit_window)
{
  Size const uhd(3840, 2160);
  EXPECT_EQ(UIScale(200, uhd).logical_size(uhd), Size(1920, 1080));
  EXPECT_EQ(UIScale(300, uhd).logical_size(uhd), Size(1280, 720));
  EXPECT_EQ(UIScale(300, Size(1024, 768)).percent(), 125);
  EXPECT_EQ(UIScale(200, Size(1000, 900)).percent(), 125);
  EXPECT_EQ(UIScale(200, Size(800, 600)).percent(), 100);
  EXPECT_EQ(UIScale(200, Size(320, 240)).percent(), 100);
  EXPECT_EQ(UIScale(0, uhd).percent(), 100);
}

TEST(UIScaleTest, fractional_edges_match_hit_testing)
{
  Size const pixels(3839, 2159);
  for (int percent = 100; percent <= 300; percent += 25)
  {
    UIScale const scale(percent, pixels);
    auto const size = scale.logical_size(pixels);
    EXPECT_GE(scale.to_pixels(geom::irect(size)).width(), pixels.width());
    for (int x = 0; x < pixels.width(); ++x)
    {
      geom::ipoint const pos(x, 100);
      auto const unit = scale.to_logical(pos);
      ASSERT_TRUE(geom::contains(scale.to_pixels(geom::irect(unit, Size(1, 1))), pos));
      ASSERT_LT(unit.x(), size.width());
    }
  }
}

TEST(UIScaleTest, sprites_and_clips_use_the_same_edges)
{
  struct Recorder : NullFramebuffer
  {
    geom::irect clip;
    SurfaceBlit blit;

    void push_cliprect_pixels(geom::irect const& rect) override { clip = rect; }
    void draw_surface_blits(FramebufferSurface const&, SurfaceBlit const* blits, std::size_t count) override
    {
      ASSERT_EQ(count, 1u);
      blit = blits[0];
    }
  } fb;

  fb.set_scale(UIScale(150, Size(1920, 1080)));
  geom::irect const source(2, 4, 33, 35);
  geom::ipoint const origin(11, 11);
  fb.push_cliprect(geom::irect(origin, source.size()));
  fb.draw_surface({}, source, origin);
  EXPECT_EQ(fb.blit.srcrect, source);
  EXPECT_EQ(fb.clip, geom::irect(17, 17, 63, 63));
  EXPECT_EQ(fb.blit.dstrect, fb.clip);
}

TEST(UIScaleTest, load_and_override_preference)
{
  auto load = [](std::string const& text) {
    auto doc = ReaderDocument::from_string(text);
    return Options::from_file_reader(doc.get_mapping());
  };
  auto options = load("(pingus-config (ui-scale 175))");
  EXPECT_EQ(options.ui_scale.get(), 175);
  options.merge(Options());
  EXPECT_EQ(options.ui_scale.get(), 175);
  CommandLineOptions command_line;
  command_line.ui_scale.set(200);
  options.merge(command_line);
  EXPECT_EQ(options.ui_scale.get(), 200);
  EXPECT_FALSE(load("(pingus-config (ui-scale -25))").ui_scale.is_set());
  EXPECT_FALSE(load("(pingus-config (ui-scale 115))").ui_scale.is_set());
}
