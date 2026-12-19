// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>

#include <gtest/gtest.h>

#include "engine/display/camera2d.hpp"
#include "engine/display/null_framebuffer.hpp"
#include "engine/display/scene_context.hpp"

using namespace pingus;

TEST(Camera2DTest, wheel_preserves_anchor_without_drift)
{
  Camera2D camera;
  camera.set_level({3000, 2000});
  camera.resize({0, 0, 800, 600});
  camera.center_on({1221, 983});
  auto const before = camera.visible();
  geom::ipoint const pointer(203, 197);
  auto const picked = camera.world_at(pointer);
  camera.zoom_at(pointer, 0.25f);
  EXPECT_EQ(camera.zoom(), 1);
  camera.zoom_at(pointer, 0.75f);
  EXPECT_EQ(camera.zoom(), 1.25);
  EXPECT_EQ(camera.world_at(pointer), picked);
  for (int i = 0; i < 10; ++i)
    camera.zoom_at(pointer, 1);
  EXPECT_EQ(camera.zoom(), 4);
  EXPECT_EQ(camera.world_at(pointer), picked);
  for (int i = 0; i < 5; ++i)
    camera.zoom_at(pointer, -1);
  EXPECT_EQ(camera.zoom(), 1);
  EXPECT_EQ(camera.visible(), before);
}

TEST(Camera2DTest, fit_centers_and_tracks_resize)
{
  Camera2D camera;
  camera.set_level({1920, 1200});
  camera.resize({0, 0, 800, 600});
  camera.fit();
  EXPECT_EQ(camera.viewport(), geom::irect(0, 50, 800, 550));
  EXPECT_EQ(camera.visible(), geom::irect(0, 0, 1920, 1200));
  camera.zoom_at({20, 10}, 2);
  EXPECT_EQ(camera.zoom(), 800.0 / 1920);
  camera.resize({0, 0, 960, 600});
  EXPECT_EQ(camera.zoom(), 0.5);
  camera.reset_zoom();
  EXPECT_EQ(camera.zoom(), 1);
  EXPECT_EQ(camera.center(), geom::ipoint(960, 600));
  camera.pan({-5000, -5000});
  EXPECT_EQ(camera.visible(), geom::irect(960, 600, 1920, 1200));
  EXPECT_EQ(camera.minimap_view({10, 5, 210, 105}), geom::irect(110, 55, 210, 105));
  camera.pan({5000, 5000});
  EXPECT_EQ(camera.visible(), geom::irect(0, 0, 960, 600));
}

TEST(Camera2DTest, editor_margin_and_zoom_keep_minimap_inside_level)
{
  Camera2D camera;
  camera.set_level({1600, 1000}, 512);
  camera.resize({0, 76, 1200, 1200});
  camera.fit();
  geom::irect const map(5, 12, 165, 112);
  EXPECT_EQ(camera.minimap_view(map), map);
  camera.reset_zoom();
  camera.center_on({200, 300});
  EXPECT_LT(camera.visible().left(), 0);
  EXPECT_EQ(camera.minimap_view(map), geom::irect(5, 12, 85, 99));
  auto const anchor = camera.world_at({506, 380});
  camera.zoom_at({506, 380}, 3);
  EXPECT_EQ(camera.world_at({506, 380}), anchor);
  EXPECT_EQ(camera.world_at({516, 390}), anchor + geom::ioffset(5, 5));
}

TEST(Camera2DTest, fractional_draw_and_picking_match_and_restore_ui)
{
  struct Recorder : NullFramebuffer
  {
    geom::irect painted;
    int depth = 0;
    void push_cliprect_pixels(geom::irect const&) override { ++depth; }
    void pop_cliprect() override { --depth; }
    void fill_rect_pixels(geom::irect const& r, Color const&) override { painted = r; }
  } fb;
  fb.set_scale(UIScale(200, {1600, 1200}));
  DrawingContext parent({0, 0, 800, 600});
  SceneContext scene(geom::irect{});
  Camera2D camera;
  camera.set_level({3000, 2200}, 512);
  camera.resize({0, 76, 1112, 1200});
  camera.center_on({1133, 1045});
  camera.zoom_at({605, 503}, 1);
  camera.begin(scene);
  geom::irect const object(1100, 980, 1210, 1150);
  scene.color().draw_fillrect(object, Color(255, 0, 0));
  camera.draw(parent, scene, 0);
  parent.render(fb, parent.get_rect());
  EXPECT_EQ(fb.depth, 0);
  EXPECT_EQ(fb.transform().factor(), 2);
  EXPECT_EQ(fb.painted.topleft(), camera.pixel_at(object.topleft()));
  EXPECT_EQ(fb.painted.bottomright(), camera.pixel_at(object.bottomright()));
  EXPECT_EQ(camera.world_at(fb.painted.topleft()), object.topleft());
  EXPECT_EQ(camera.world_at(fb.painted.bottomright()), object.bottomright());
}

TEST(Camera2DTest, pinch_keeps_the_anchor_and_uses_wheel_limits)
{
  Camera2D camera;
  camera.set_level({3000, 2000});
  camera.resize({0, 0, 800, 600});
  camera.center_on({1221, 983});
  geom::ipoint const pointer(203, 197);
  auto const picked = camera.world_at(pointer);

  camera.pinch(1.5f, static_cast<float>(pointer.x()), static_cast<float>(pointer.y()), 0, 0);
  EXPECT_NEAR(camera.zoom(), 1.5, 1e-9);
  auto const zoomed = camera.world_at(pointer);
  EXPECT_LE(std::abs(zoomed.x() - picked.x()), 1);
  EXPECT_LE(std::abs(zoomed.y() - picked.y()), 1);

  camera.pinch(1.2f, 233, 185, 30, -12);
  auto const panned = camera.world_at({233, 185});
  EXPECT_LE(std::abs(panned.x() - picked.x()), 1);
  EXPECT_LE(std::abs(panned.y() - picked.y()), 1);
  EXPECT_NEAR(camera.zoom(), 1.8, 1e-5);

  camera.zoom_at({233, 185}, 1);
  EXPECT_EQ(camera.zoom(), 2);

  camera.pinch(10, 233, 185, 0, 0);
  EXPECT_EQ(camera.zoom(), 4);
  camera.pinch(0.01f, 233, 185, 0, 0);
  EXPECT_NEAR(camera.zoom(), 800.0 / 3000, 1e-9);

  Camera2D small;
  small.set_level({100, 80});
  small.resize({0, 0, 800, 600});
  small.pinch(0.1f, 400, 300, 0, 0);
  EXPECT_EQ(small.zoom(), 1);
}

TEST(Camera2DTest, restores_zoom_focus_and_fit_across_window_sizes)
{
  Camera2D camera;
  camera.set_level({3000, 2000});
  camera.resize({0, 0, 800, 600});
  camera.center_on({1221, 983});
  camera.zoom_at({203, 197}, 4);
  auto const saved = camera.view();
  auto const origin = camera.pixel_at({0, 0});
  auto const focus = camera.center();
  camera.fit();
  auto const fitted = camera.view();
  camera.restore(saved);
  EXPECT_EQ(camera.pixel_at({0, 0}), origin);
  EXPECT_EQ(camera.zoom(), 3);
  camera.resize({0, 0, 900, 600});
  camera.restore(saved);
  EXPECT_EQ(camera.center(), focus);
  camera.restore(fitted);
  EXPECT_DOUBLE_EQ(camera.zoom(), 0.3);
  camera.resize({0, 0, 1500, 1000});
  EXPECT_DOUBLE_EQ(camera.zoom(), 0.5);
}
