// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/screens/playback.hpp"

namespace pingus {

void
Playback::set_mode(Mode mode)
{
  if (mode == m_mode)
    return;

  if (mode == FastForward)
  {
    sound::PingusSound::play_sound("vcr-engage", 0.65f);
    m_winding = sound::PingusSound::play_loop("vcr-wind", 0.35f);
  }
  else if (m_mode == FastForward)
  {
    m_winding.reset();
    sound::PingusSound::play_sound("vcr-release", 0.65f);
  }
  else
  {
    sound::PingusSound::play_sound(mode == Paused ? "plop2" : "tick", 0.55f);
  }

  m_mode = mode;
}

} // namespace pingus
