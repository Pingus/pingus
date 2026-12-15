// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_SCREENS_PLAYBACK_HPP
#define HEADER_PINGUS_PINGUS_SCREENS_PLAYBACK_HPP

#include <memory>

#include "engine/sound/sound.hpp"

namespace pingus {

/** The effective playback mode of a level or demo and its audible feedback. */
class Playback
{
public:
  enum Mode { Normal, Paused, FastForward };

  Mode mode() const { return m_mode; }
  void set_mode(Mode mode);

private:
  Mode m_mode = Normal;
  std::unique_ptr<sound::SoundLoop> m_winding;
};

} // namespace pingus

#endif
