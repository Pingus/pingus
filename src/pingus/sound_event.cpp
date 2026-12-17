// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/sound_event.hpp"

#include <cmath>
#include <map>
#include <stdexcept>

#include "engine/sound/sound.hpp"
#include "util/pathname.hpp"
#include "util/reader.hpp"

namespace pingus {

namespace {

auto load_events()
{
  auto const doc = load_document(Pathname("sounds/events.scm"));
  ReaderCollection bindings;
  if (doc.get_root().get_name() != "pingus-sounds" ||
      !doc.get_root().get_mapping().read("events", bindings))
    throw std::runtime_error("Invalid sound event map in sounds/events.scm");

  std::map<std::string, SoundEffect, std::less<>> events;
  for (auto const& item : bindings.get_objects())
  {
    auto const event = item.get_name();
    auto const mapping = item.get_mapping();
    SoundEffect effect;
    bool silent = false;
    bool optional = false;
    mapping.read("silent", silent);
    mapping.read("optional", optional);
    mapping.read("sample", effect.name);
    mapping.read("volume", effect.volume);
    if (silent != effect.name.empty() || !std::isfinite(effect.volume) || effect.volume < 0)
      throw std::runtime_error("Invalid sound binding for '" + event + "'");
    if (!silent && !Pathname("sounds/" + effect.name + ".wav").exist())
    {
      if (!optional)
        throw std::runtime_error("Missing sample '" + effect.name + "' for sound event '" + event + "'");
      effect.name.clear();
    }
    if (!events.emplace(event, effect).second)
      throw std::runtime_error("Duplicate sound event '" + event + "'");
  }
  return events;
}

} // namespace

SoundEffect const&
sound_event(std::string_view event)
{
  static auto const events = load_events();
  auto const it = events.find(event);
  if (it == events.end())
    throw std::runtime_error("Unknown sound event '" + std::string(event) + "'");
  return it->second;
}

void
SoundEffect::play(float panning) const
{
  if (!name.empty())
    sound::PingusSound::play_sound(name, volume, panning);
}

std::unique_ptr<sound::SoundLoop>
SoundEffect::loop() const
{
  if (name.empty()) return {};
  return sound::PingusSound::play_loop(name, volume);
}

} // namespace pingus
