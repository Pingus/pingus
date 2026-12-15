// Pingus - A free Lemmings clone
// Copyright (C) 2000 Ingo Ruhnke <grumbel@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "engine/sound/sound_real.hpp"

#include <SDL3/SDL.h>
#include <stdexcept>

#include <logmich/log.hpp>
#include <wstsound/sound_source.hpp>
#include <wstsound/openal_system.hpp>
#include <wstsound/sound_manager.hpp>

#include "pingus/globals.hpp"
#include "pingus/path_manager.hpp"
#include "util/raise_exception.hpp"
#include "util/system.hpp"
#include <sstream>

namespace pingus::sound {

PingusSoundReal::PingusSoundReal() :
  m_sound_manager(),
  m_music_source(),
  m_music_volume(1.0f),
  m_sound_volume(1.0f),
  m_master_volume(1.0f)
{
#ifdef ANDROID
  // APK assets are not real files; feed wstsound via System::read_file.
  m_sound_manager = std::make_unique<wstsound::SoundManager>(
    [](std::filesystem::path const& path) -> std::unique_ptr<std::istream> {
      try
      {
        std::string body = System::read_file(path.string());
        return std::make_unique<std::istringstream>(std::move(body));
      }
      catch (std::exception const& err)
      {
        log_error("sound open {}: {}", path.string(), err.what());
        return std::unique_ptr<std::istream>();
      }
    });
#else
  m_sound_manager = std::make_unique<wstsound::SoundManager>();
#endif
  if (m_sound_manager->is_dummy())
  {
    log_error("OpenAL device init failed; audio is silent (dummy backend)");
  }
  else
  {
    log_info("OpenAL audio device ready");
  }
}

PingusSoundReal::~PingusSoundReal()
{
  real_stop_music();
}

void
PingusSoundReal::update(float delta)
{
  m_sound_manager->update(delta);
}

wstsound::SoundSourcePtr
PingusSoundReal::prepare_sound(std::string const& name, float volume, float panning)
{
  if (!globals::sound_enabled || m_master_volume <= 0 || m_sound_volume <= 0)
    return {};

  auto const filename = g_path_manager.complete("sounds/" + name + ".wav");
  auto source = m_sound_manager->sound().prepare(filename, wstsound::SoundSourceType::STATIC);

#ifndef __EMSCRIPTEN__
  // Listener-relative 2D panning. Mono + PannerNode has crashed on Emscripten.
  source->set_relative(true);
  source->set_position(panning, 0.0f, 0.0f);
#else
  (void)panning;
#endif
  source->set_gain(volume * m_sound_volume * m_master_volume);
  return source;
}

void
PingusSoundReal::real_play_sound(std::string const& name, float volume, float panning)
{
  if (auto source = prepare_sound(name, volume, panning))
  {
    source->play();
    m_sound_manager->manage(std::move(source));
  }
}

std::unique_ptr<SoundLoop>
PingusSoundReal::real_play_loop(std::string const& name, float volume)
{
  struct Loop final : SoundLoop
  {
    explicit Loop(wstsound::SoundSourcePtr source_) : source(std::move(source_)) {}
    wstsound::SoundSourcePtr source;
  };

  auto source = prepare_sound(name, volume, 0.0f);
  if (!source)
    return {};

  source->set_looping(true);
  source->play();
  return std::make_unique<Loop>(std::move(source));
}

void
PingusSoundReal::real_stop_music()
{
  if (m_music_source)
  {
    m_music_source->finish();
    m_music_source = {};
  }
}

void
PingusSoundReal::real_play_music(std::string const& filename, float volume, bool loop)
{
  if (globals::music_enabled &&
      m_master_volume > 0 &&
      m_music_volume > 0)
  {
    log_info("PingusSoundReal: Playing music: {} (dummy={})",
             filename, m_sound_manager->is_dummy());

    real_stop_music();

    try
    {
      m_music_source = m_sound_manager->music().prepare(filename, wstsound::SoundSourceType::STREAM);
    }
    catch (std::exception const& err)
    {
      log_error("PingusSoundReal: music prepare failed: {}", err.what());
      return;
    }
    // if (!music_sample)
    // {
    //   log_error("Can't load music: {}' -- skipping\n  Mix_Error: {}", filename, Mix_GetError());
    //   return;
    // }
    m_music_source->set_looping(loop);
    m_music_source->set_gain(volume * m_music_volume * m_master_volume);
    m_music_source->play();
  }
}

void
PingusSoundReal::set_sound_volume(float volume)
{
  m_sound_volume = volume;
  apply_volume_changes();
}

void
PingusSoundReal::set_music_volume(float volume)
{
  m_music_volume = volume;
  apply_volume_changes();
}

void
PingusSoundReal::set_master_volume(float volume)
{
  m_master_volume = volume;
  apply_volume_changes();

}

float
PingusSoundReal::get_sound_volume() const
{
  return m_sound_volume;
}

float
PingusSoundReal::get_music_volume() const
{
  return m_music_volume;
}

float
PingusSoundReal::get_master_volume() const
{
  return m_master_volume;
}

void
PingusSoundReal::apply_volume_changes() // NOLINT
{
  m_sound_manager->sound().set_gain(m_sound_volume * m_master_volume);
  m_sound_manager->music().set_gain(m_music_volume * m_master_volume);
}

} // namespace pingus::sound

/* EOF */

