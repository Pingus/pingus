// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine/display/camera2d.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

#include "engine/display/framebuffer.hpp"
#include "engine/display/scene_context.hpp"

namespace pingus {
namespace {

constexpr std::array steps{0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 3.0, 4.0};

geom::ipoint midpoint(geom::irect const& r)
{
  return r.topleft() + geom::ioffset(r.width() / 2, r.height() / 2);
}

class CameraDrawingRequest final : public DrawingRequest
{
public:
  CameraDrawingRequest(SceneContext& scene, geom::irect viewport,
                       PixelTransform transform, float depth) :
    DrawingRequest({}, depth),
    m_scene(scene), m_viewport(viewport), m_transform(transform)
  {}

  void render(Framebuffer& fb, geom::irect const&) override
  {
    struct Restore
    {
      Framebuffer& target;
      PixelTransform transform;
      ~Restore() { target.set_transform(transform); target.pop_cliprect(); }
    };
    fb.push_cliprect_pixels(m_viewport);
    Restore restore{fb, fb.transform()};
    fb.set_transform(m_transform);
    m_scene.render(fb, m_scene.color().get_rect());
  }

private:
  SceneContext& m_scene;
  geom::irect m_viewport;
  PixelTransform m_transform;
};

} // namespace

void
Camera2D::set_level(geom::isize size, int margin)
{
  m_size = {std::max(1, size.width()), std::max(1, size.height())};
  m_margin = std::max(0, margin);
  if (m_fitted)
    fit();
  else
    place(zoom(), m_x, m_y);
}

void
Camera2D::resize(geom::irect const& area)
{
  if (area.is_empty() || area == m_area) return;
  auto const delta = midpoint(area) - midpoint(m_area);
  m_area = area;
  if (m_fitted)
    fit();
  else
    place(zoom(), m_x + delta.x(), m_y + delta.y());
}

void
Camera2D::place(double scale, double x, double y)
{
  PixelTransform const transform(scale);
  int const w = std::max(1, transform.pixels(m_size.width()));
  int const h = std::max(1, transform.pixels(m_size.height()));
  int const margin = transform.pixels(m_margin);
  auto align = [margin](int start, int end, int length, double offset) -> double {
    if (length + 2 * margin <= end - start)
      return start + (end - start - length) / 2;
    return std::clamp<double>(offset, end - length - margin, start + margin);
  };
  m_x = align(m_area.left(), m_area.right(), w, x);
  m_y = align(m_area.top(), m_area.bottom(), h, y);
  geom::ipoint const origin(static_cast<int>(std::round(m_x)), static_cast<int>(std::round(m_y)));
  m_transform = PixelTransform(scale, origin);
  m_viewport = m_margin ? m_area :
    geom::irect(std::max(origin.x(), m_area.left()), std::max(origin.y(), m_area.top()),
                std::min(origin.x() + w, m_area.right()), std::min(origin.y() + h, m_area.bottom()));
}

geom::irect
Camera2D::visible() const
{
  // Include partially visible tiles, even when several world units
  // collapse to the same pixel at fit scale.
  auto const origin = pixel_at({0, 0});
  auto const start = m_viewport.topleft() - origin;
  auto const end = m_viewport.bottomright() - origin;
  return {static_cast<int>(std::floor(start.x() / zoom())),
          static_cast<int>(std::floor(start.y() / zoom())),
          end.x() == m_transform.pixels(m_size.width()) ? m_size.width() : static_cast<int>(std::ceil(end.x() / zoom())),
          end.y() == m_transform.pixels(m_size.height()) ? m_size.height() : static_cast<int>(std::ceil(end.y() / zoom()))};
}

geom::irect
Camera2D::minimap_view(geom::irect const& map) const
{
  auto const view = visible();
  auto project = [](int pos, int extent, int length) {
    return static_cast<double>(std::clamp(pos, 0, extent)) * length / extent;
  };
  return {map.left() + static_cast<int>(project(view.left(), m_size.width(), map.width())),
          map.top() + static_cast<int>(project(view.top(), m_size.height(), map.height())),
          map.left() + static_cast<int>(std::ceil(project(view.right(), m_size.width(), map.width()))),
          map.top() + static_cast<int>(std::ceil(project(view.bottom(), m_size.height(), map.height())))};
}

geom::ipoint
Camera2D::center() const
{
  return world_at(midpoint(m_viewport));
}

void
Camera2D::center_on(geom::ipoint const& pos)
{
  auto const center_pixel = midpoint(m_area);
  place(zoom(), center_pixel.x() - zoom() * pos.x(), center_pixel.y() - zoom() * pos.y());
}

Camera2D::View
Camera2D::view() const
{
  auto const offset = pixel_at({0, 0}) - midpoint(m_area);
  return {offset.x(), offset.y(), static_cast<float>(zoom()), m_fitted};
}

void
Camera2D::restore(View const& saved)
{
  if (saved.fitted)
  {
    fit();
    return;
  }
  if (!std::isfinite(saved.scale) || saved.scale <= 0 || saved.scale > steps.back())
    throw std::runtime_error("Invalid camera zoom");
  m_fitted = false;
  m_wheel = 0;
  auto const center_pixel = midpoint(m_area);
  place(saved.scale, double(center_pixel.x()) + saved.x, double(center_pixel.y()) + saved.y);
}

void
Camera2D::pan(double dx, double dy)
{
  place(zoom(), m_x + dx, m_y + dy);
}

void
Camera2D::pan(geom::ioffset pixels)
{
  pan(static_cast<double>(pixels.x()), static_cast<double>(pixels.y()));
}

double
Camera2D::fit_scale() const
{
  return std::min({steps.back(), static_cast<double>(m_area.width()) / m_size.width(),
                   static_cast<double>(m_area.height()) / m_size.height()});
}

void
Camera2D::fit()
{
  m_fitted = true;
  m_wheel = 0;
  double const scale = fit_scale();
  PixelTransform const transform(scale);
  place(scale, m_area.left() + (m_area.width() - transform.pixels(m_size.width())) / 2,
               m_area.top() + (m_area.height() - transform.pixels(m_size.height())) / 2);
}

void
Camera2D::rescale(double scale, geom::ipoint anchor)
{
  if (scale == zoom()) return;
  double const ratio = scale / zoom();
  place(scale, anchor.x() - (anchor.x() - m_x) * ratio,
               anchor.y() - (anchor.y() - m_y) * ratio);
}

void
Camera2D::reset_zoom()
{
  m_fitted = false;
  m_wheel = 0;
  rescale(1.0, midpoint(m_area));
}

void
Camera2D::pinch(float scale, float x, float y, float dx, float dy)
{
  if (std::isfinite(dx) && std::isfinite(dy) && (dx != 0.f || dy != 0.f))
  {
    m_fitted = false;
    pan(static_cast<double>(dx), static_cast<double>(dy));
  }
  if (!std::isfinite(scale) || scale <= 0.f || scale == 1.f)
    return;
  if (m_viewport.width() < 1 || m_viewport.height() < 1)
    return;

  geom::ipoint anchor(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
  anchor = {std::clamp(anchor.x(), m_viewport.left(), m_viewport.right() - 1),
            std::clamp(anchor.y(), m_viewport.top(), m_viewport.bottom() - 1)};
  double const limited = std::clamp(zoom() * static_cast<double>(scale),
                                     std::min(1.0, fit_scale()), steps.back());
  if (limited == zoom())
    return;
  m_fitted = false;
  m_wheel = 0;
  rescale(limited, anchor);
}

void
Camera2D::zoom_at(geom::ipoint const& pointer, float wheel)
{
  if (!std::isfinite(wheel) || !geom::contains(m_viewport, pointer)) return;
  m_wheel += std::clamp(wheel, -10.0f, 10.0f);
  double scale = zoom();
  while (m_wheel >= 1.0f)
  {
    auto const it = std::upper_bound(steps.begin(), steps.end(), scale);
    if (it != steps.end()) scale = *it;
    m_wheel -= 1.0f;
  }
  while (m_wheel <= -1.0f)
  {
    auto const it = std::lower_bound(steps.begin(), steps.end(), scale);
    double const minimum = std::min({1.0, fit_scale(), scale});
    scale = it == steps.begin() ? minimum : std::max(minimum, *std::prev(it));
    m_wheel += 1.0f;
  }
  if (scale != zoom())
  {
    m_fitted = false;
    rescale(scale, pointer);
  }
}

void
Camera2D::begin(SceneContext& scene) const
{
  auto const view = visible();
  scene.clear();
  scene.set_rect(geom::irect(view.size()));
  scene.reset_modelview();
  scene.translate(-view.left(), -view.top());
}

void
Camera2D::draw(DrawingContext& parent, SceneContext& scene, float z) const
{
  // Commands are relative to the visible world rectangle so tile culling
  // and parallax can continue to use the drawing context in world units.
  PixelTransform const transform(zoom(), pixel_at({0, 0}), visible().topleft());
  parent.draw(new CameraDrawingRequest(scene, m_viewport, transform, z));
}

} // namespace pingus
