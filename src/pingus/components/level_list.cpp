// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/components/level_list.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <stdexcept>

#include "engine/display/surface.hpp"
#include "math/random.hpp"

namespace pingus {

namespace {

// Draw at the final logical height so the chalk grain and stroke width
// stay the same for short and long lists. Both thumb colors use the same
// seed so the outline doesn't shift on hover.
Sprite make_chalk_frame(int height, Color chalk, bool grip)
{
  constexpr int width = 28;
  Surface surface(width, height);
  if (!surface)
    throw std::runtime_error(std::format("Cannot create scrollbar surface: {}", SDL_GetError()));

  Random random;
  float drift = 0.0f;
  for (int y = 0; y < height; ++y)
  {
    drift = 0.94f * drift + 0.45f * (random.next_float() - 0.5f);
    auto* pixel = surface.get_data() + y * surface.get_pitch();
    for (int x = 0; x < width; ++x, pixel += 4)
    {
      float const u = static_cast<float>(x) + 0.5f - width / 2 - drift;
      float const v = static_cast<float>(y) + 0.5f - 0.08f * u;
      float const edge = std::min({10.0f - std::abs(u), v - 2.0f, static_cast<float>(height) - 2.0f - v});
      float stroke = (grip ? 2.5f : 1.6f) - std::abs(edge);
      if (grip && height >= 24 && std::abs(u) < 5.5f)
      {
        float const mid = v - 0.5f * static_cast<float>(height);
        for (float offset : {-5.0f, 0.0f, 5.0f})
          stroke = std::max(stroke, 1.65f - std::abs(mid - offset));
      }

      float const grain = random.next_float();
      float const coverage = std::clamp(stroke + grain * 1.4f - 0.65f, 0.0f, 1.0f);
      pixel[0] = chalk.r;
      pixel[1] = chalk.g;
      pixel[2] = chalk.b;
      pixel[3] = static_cast<uint8_t>(chalk.a * coverage * (0.75f + grain * 0.25f));
    }
  }
  return Sprite(surface);
}

} // namespace

void
LevelList::reset_list(int count)
{
  scroll.reset(count);
  if (!scroll.scrollable()) return;

  if (!rail)
    rail = make_chalk_frame(track.height(), Color(255, 255, 255, 115), false);
  if (!thumb || thumb.get_height() != scroll.thumb_height())
  {
    thumb = make_chalk_frame(scroll.thumb_height(), Color(255, 255, 255), true);
    thumb_hover = make_chalk_frame(scroll.thumb_height(), Color(255, 255, 0), true);
  }
}

} // namespace pingus
