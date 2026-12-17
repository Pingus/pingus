// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/screens/playback.hpp"

#include <algorithm>
#include <cmath>

#include "engine/display/drawing_context.hpp"
#include "engine/display/framebuffer.hpp"
#include "math/random.hpp"
#include "pingus/globals.hpp"
#include "pingus/sound_event.hpp"

namespace pingus {
namespace {

constexpr float tracking_period = 1.8f;

// Draw in the camera's pixel viewport so the tracking lines stay fine at
// any zoom or UI scale. Only the narrow rolling bands touch the picture.
class TapeTracking final : public DrawingRequest
{
public:
  TapeTracking(geom::irect viewport, float time, float depth) :
    DrawingRequest({}, depth), m_viewport(viewport), m_time(time)
  {}

  void render(Framebuffer& fb, geom::irect const&) override
  {
    // Refresh the broken streaks at video rate, independently of game time.
    Random noise(static_cast<uint32_t>(m_time * 25));
    int const line = std::max(1, m_viewport.height() / 600);
    int const width = m_viewport.width();
    auto band = [&](float offset, int streaks) {
      float const phase = std::fmod(offset + m_time / tracking_period, 1.0f);
      int const y = m_viewport.bottom() + 10 * line -
        static_cast<int>(phase * (m_viewport.height() + 20 * line));
      auto strip = [&](int x, int row, int length, int rows, Color color) {
        int const left = m_viewport.left() + x;
        int const top = y + row * line;
        geom::irect const area(left, top, left + length, top + rows * line);
        auto const rect = geom::intersection(m_viewport, area);
        if (!rect.is_empty()) fb.fill_rect_pixels(rect, color);
      };

      strip(0, -4, width, 8, Color(210, 230, 255, 10));
      strip(0, -1, width, 1, Color(235, 245, 255, 24));
      strip(0,  1, width, 2, Color(0, 0, 0, 18));
      for (int i = 0; i < streaks; ++i)
      {
        int const length = 1 + noise.next_int(width / 7);
        int const x = noise.next_int(width + length) - length;
        // Bias streaks towards the centre of the band.
        int const row = noise.next_int(10) + noise.next_int(10) - 9;
        strip(x, row, length, 1, Color(235, 245, 255, 32 + noise.next_int(32)));
      }
    };
    band(0.25f, 22);
    band(0.68f, 9);
  }

private:
  geom::irect m_viewport;
  float m_time;
};

} // namespace

int
Playback::advance(float seconds, int delay_ms)
{
  if (m_mode == Paused) return 0;
  if (m_mode == FastForward)
    m_tracking_time = std::fmod(m_tracking_time + seconds, tracking_period);

  // --speed 0 means fastest. A zero tick duration cannot consume time.
  int const delay = std::clamp(delay_ms, 1, 1000);
  int const scale = m_mode == FastForward ? globals::fast_forward_time_scale : 1;
  m_tick_fraction += static_cast<double>(std::lround(seconds * 1000)) * scale / delay;
  int const ticks = static_cast<int>(m_tick_fraction);
  m_tick_fraction -= ticks;
  return ticks;
}

void
Playback::draw_effect(DrawingContext& gc, geom::irect const& viewport, float depth) const
{
  if (m_mode == FastForward && !viewport.is_empty())
    gc.draw(new TapeTracking(viewport, m_tracking_time, depth));
}

void
Playback::set_mode(Mode mode)
{
  if (mode == m_mode)
    return;

  if (mode == FastForward)
  {
    m_tracking_time = 0;
    sound_event("fast-forward-start").play();
    m_winding = sound_event("fast-forward-loop").loop();
  }
  else if (m_mode == FastForward)
  {
    m_winding.reset();
    sound_event("fast-forward-end").play();
  }
  else
  {
    sound_event(mode == Paused ? "paused" : "resumed").play();
  }

  m_mode = mode;
}

} // namespace pingus
