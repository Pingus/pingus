// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_CAMERA2D_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_CAMERA2D_HPP

#include "engine/display/pixel_transform.hpp"

namespace pingus {

class DrawingContext;
class SceneContext;

/** A level camera in framebuffer pixels. The editor allows a margin
    around the level, while play mode clips to the level itself. */
class Camera2D
{
public:
  void set_level(geom::isize size, int margin = 0);
  void resize(geom::irect const& area);
  void center_on(geom::ipoint const& pos);
  void pan(geom::ioffset pixels);
  void pan(double dx, double dy);
  void zoom_at(geom::ipoint const& pointer, float wheel);
  /** Scale around a framebuffer pixel and pan by the finger travel.
      The anchor is clamped into the viewport. Scale 1 leaves the zoom alone. */
  void pinch(float scale, float x, float y, float dx, float dy);
  void reset_zoom();
  void fit();

  // Pixel offset from the middle of the window keeps the same focus
  // even when a session is reopened at a different resolution.
  struct View
  {
    int x = 0;
    int y = 0;
    float scale = 1;
    bool fitted = false;
  };
  View view() const;
  void restore(View const& view);

  double zoom() const { return m_transform.factor(); }
  geom::irect viewport() const { return m_viewport; }
  geom::irect visible() const;
  geom::irect minimap_view(geom::irect const& map) const;
  geom::ipoint center() const;
  geom::ipoint world_at(geom::ipoint const& p) const { return m_transform.to_logical(p); }
  geom::ipoint pixel_at(geom::ipoint const& p) const { return m_transform.to_pixels(p); }

  void begin(SceneContext& scene) const;
  void draw(DrawingContext& parent, SceneContext& scene, float z) const;

private:
  void place(double scale, double x, double y);
  void rescale(double scale, geom::ipoint anchor);
  double fit_scale() const;

  geom::isize m_size{1, 1};
  int m_margin = 0;
  geom::irect m_area{0, 0, 1, 1};
  geom::irect m_viewport{0, 0, 1, 1};
  // Keep the unrounded origin between wheel steps to avoid drift.
  double m_x = 0;
  double m_y = 0;
  PixelTransform m_transform;
  float m_wheel = 0;
  bool m_fitted = false;
};

} // namespace pingus

#endif
