// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/screens/playback.hpp"

#include <algorithm>
#include <cmath>

#include "pingus/globals.hpp"
#include "pingus/sound_event.hpp"

namespace pingus {

int
Playback::advance(float seconds, int delay_ms)
{
  if (m_mode == Paused) return 0;
  // --speed 0 means fastest. A zero tick duration cannot consume time.
  int const delay = std::clamp(delay_ms, 1, 1000);
  int const scale = m_mode == FastForward ? globals::fast_forward_time_scale : 1;
  m_tick_fraction += static_cast<double>(std::lround(seconds * 1000)) * scale / delay;
  int const ticks = static_cast<int>(m_tick_fraction);
  m_tick_fraction -= ticks;
  return ticks;
}

void
Playback::set_mode(Mode mode)
{
  if (mode == m_mode)
    return;

  if (mode == FastForward)
  {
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
