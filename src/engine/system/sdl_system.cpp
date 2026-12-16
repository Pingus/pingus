// Pingus - A free Lemmings clone
// Copyright (C) 1998-2011 Ingo Ruhnke <grumbel@gmail.com>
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

#include "engine/system/sdl_system.hpp"

#include <SDL3_image/SDL_image.h>

#include <logmich/log.hpp>

#include "engine/display/display.hpp"
#include "math/size.hpp"
#include "util/pathname.hpp"

namespace pingus {

SDLSystem::SDLSystem()
{
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK))
  {
    log_error("Unable to initialize SDL: {}", SDL_GetError());
    exit(1);
  }
  else
  {
    atexit(SDL_Quit);
    atexit(Display::shutdown);
  }
}

SDLSystem::~SDLSystem()
{
}

bool
SDLSystem::create_window(FramebufferType framebuffer_type, Size const& size, bool fullscreen, bool resizable)
{
  return Display::create_window(framebuffer_type, size, fullscreen, resizable);
}

} // namespace pingus

/* EOF */
