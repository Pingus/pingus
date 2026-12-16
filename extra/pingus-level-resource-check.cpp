// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <array>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>

#ifndef PINGUS_NO_SOUND
#include <wstsound/sound_file.hpp>
#endif

#include "engine/sound/sound.hpp"
#include "engine/sound/sound_dummy.hpp"
#include "engine/display/display.hpp"
#include "engine/display/font.hpp"
#include "pingus/world.hpp"
#include "pingus/resource.hpp"
#include "pingus/fonts.hpp"
#include "pingus/path_manager.hpp"
#include "pingus/pingus_level.hpp"
#include "pingus/globals.hpp"

using namespace pingus;

namespace {

void check_music(std::string const& name)
{
  if (name.empty() || name == "none") return;

  auto const filename = g_path_manager.complete("music/" + name);
#ifdef PINGUS_NO_SOUND
  if (!std::filesystem::is_regular_file(filename))
    throw std::runtime_error("Missing music file " + filename);
#else
  auto stream = wstsound::SoundFile::from_file(filename);
  std::array<char, 4096> samples;
  if (stream->read(samples.data(), samples.size()) == 0)
    throw std::runtime_error("No audio samples in " + filename);
#endif
}

} // namespace

/** Load a level and create the World for each given level, this
    allows to track missing resources and other problems in level
    creation */
int main(int argc, char** argv)
{
  g_path_manager.set_path("data");
  Resource::init();

  Display::create_window(FramebufferType::NULL_FRAMEBUFFER, geom::isize(640, 480), false, false);

  pingus::fonts::init();
  sound::PingusSound::init(std::make_unique<sound::PingusSoundDummy>());
#ifdef PINGUS_NO_SOUND
  std::cerr << "Sound disabled. Checking music file existence only.\n";
#endif

  int status = EXIT_SUCCESS;
  for(int i = 1; i < argc; ++i)
  {
    try
    {
      std::cout << "Processing: " << argv[i] << " " << i << "/" << (argc-1) << std::endl;
      PingusLevel plf(Pathname(argv[i], Pathname::SYSTEM_PATH));
      World world(plf);
      check_music(plf.get_music());
    }
    catch(std::exception const& err)
    {
      std::cerr << argv[i] << ": " << err.what() << '\n';
      status = EXIT_FAILURE;
    }
  }

  pingus::sound::PingusSound::deinit();
  pingus::fonts::deinit();
  Resource::deinit();

  return status;
}

/* EOF */
