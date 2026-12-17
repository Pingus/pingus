// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_SOUND_EVENT_HPP
#define HEADER_PINGUS_PINGUS_SOUND_EVENT_HPP

#include <memory>
#include <string>
#include <string_view>

#include "engine/sound/sound_impl.hpp"

namespace pingus {

/** The sample and mix level assigned to an event. An empty name is silent. */
struct SoundEffect
{
  std::string name = {};
  float volume = 1.0f;

  void play(float panning = 0.0f) const;
  [[nodiscard]] std::unique_ptr<sound::SoundLoop> loop() const;
};

/** Look up the event in sounds/events.scm. */
SoundEffect const& sound_event(std::string_view event);

} // namespace pingus

#endif
