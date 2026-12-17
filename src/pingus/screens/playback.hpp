// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_SCREENS_PLAYBACK_HPP
#define HEADER_PINGUS_PINGUS_SCREENS_PLAYBACK_HPP

#include <memory>

#include <geom/fwd.hpp>

#include "engine/sound/sound.hpp"

namespace pingus {

class DrawingContext;

/** The effective playback mode of a level or demo and its audiovisual feedback. */
class Playback
{
public:
  enum Mode { Normal, Paused, FastForward };

  /** Convert elapsed wall time to fixed simulation ticks. */
  int advance(float seconds, int delay_ms);
  void draw_effect(DrawingContext& gc, geom::irect const& viewport, float depth) const;

  Mode mode() const { return m_mode; }
  void set_mode(Mode mode);

private:
  Mode m_mode = Normal;
  double m_tick_fraction = 0;
  float m_tracking_time = 0;
  std::unique_ptr<sound::SoundLoop> m_winding;
};

} // namespace pingus

#endif
