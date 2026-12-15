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

#include "engine/display/display.hpp"

#include "util/print.hpp"

#include <stdexcept>
#include <algorithm>
#include <sstream>
#include <iostream>

#include <geom/io.hpp>
#include <logmich/log.hpp>

#include "engine/display/sdl_framebuffer.hpp"
#include "engine/screen/screen_manager.hpp"
#include "engine/display/opengl/opengl_framebuffer.hpp"
#include "engine/display/null_framebuffer.hpp"

namespace pingus {

std::unique_ptr<Framebuffer> Display::s_framebuffer;
int Display::s_requested_scale = UIScale::minimum;

void
Display::flip_display()
{
  return s_framebuffer->flip();
}

int
Display::get_width()
{
  return get_size().width();
}

int
Display::get_height()
{
  return get_size().height();
}

geom::isize
Display::get_size()
{
  return get_ui_scale().logical_size(get_pixel_size());
}

UIScale
Display::get_ui_scale()
{
  return s_framebuffer ? s_framebuffer->scale() : UIScale();
}

void
Display::set_ui_scale(int percent)
{
  s_requested_scale = percent;
  if (s_framebuffer)
    update_layout();
}

void
Display::update_layout()
{
  s_framebuffer->set_scale(UIScale(s_requested_scale, get_pixel_size()));
  if (ScreenManager::instance())
    ScreenManager::instance()->resize(get_size());
}

geom::isize
Display::get_pixel_size()
{
  return s_framebuffer ? s_framebuffer->get_size() : geom::isize(0, 0);
}

void
Display::resize(geom::isize const& size_)
{
  // Limit Window size so some reasonable minimum
  geom::isize size(size_.width() < 640 ? 640 : size_.width(),
            size_.height() < 480 ? 480 : size_.height());

  Display::set_video_mode(size, is_fullscreen(), true);
}

bool
Display::is_fullscreen()
{
  return s_framebuffer->is_fullscreen();
}

bool
Display::is_resizable()
{
  return s_framebuffer->is_resizable();
}

bool
Display::has_grab()
{
  return s_framebuffer->has_grab();
}

bool
Display::create_window(FramebufferType framebuffer_type, geom::isize const& size, bool fullscreen, bool resizable)
{
  assert(!s_framebuffer.get());

  log_info("{} {} {}", FramebufferType_to_string(framebuffer_type), (size), (fullscreen?"fullscreen":"window"));
  // Always print to stderr so handheld/port builds show this without log level tweaks.
  print_err("Display::create_window: type={} size={}x{} fullscreen={} resizable={}",
            FramebufferType_to_string(framebuffer_type),
            size.width(), size.height(),
            fullscreen ? "yes" : "no", resizable ? "yes" : "no");

  // Build into a local first so a failed set_video_mode does not leave a
  // half-initialized framebuffer in s_framebuffer. The SDL fallback path in
  // PingusMain::run() calls create_window again; without this reset the
  // assert above aborts (seen on R36S/ArkOS when GLES context creation fails).
  std::unique_ptr<Framebuffer> fb;
  switch (framebuffer_type)
  {
    case FramebufferType::OPENGL:
      fb = std::unique_ptr<Framebuffer>(new OpenGLFramebuffer());
      break;

    case FramebufferType::NULL_FRAMEBUFFER:
      fb = std::unique_ptr<Framebuffer>(new NullFramebuffer());
      break;

    case FramebufferType::SDL:
      fb = std::unique_ptr<Framebuffer>(new SDLFramebuffer());
      break;

    default:
      assert(false && "Unknown framebuffer_type");
      break;
  }

  if (!fb->set_video_mode(size, fullscreen, resizable))
  {
    print_err("Display::create_window: set_video_mode failed for {}",
              FramebufferType_to_string(framebuffer_type));
    fb.reset();
    return false;
  }
  s_framebuffer = std::move(fb);
  update_layout();
  print_err("Display::create_window: ok");
  return true;
}

void
Display::set_video_mode(geom::isize const& size, bool fullscreen, bool resizable)
{
  if (fullscreen)
  {
    geom::isize new_size = find_closest_fullscreen_video_mode(size);
    s_framebuffer->set_video_mode(new_size, fullscreen, resizable);
  }
  else
  {
    s_framebuffer->set_video_mode(size, fullscreen, resizable);
  }

  update_layout();
}

Framebuffer*
Display::get_framebuffer()
{
  return s_framebuffer.get();
}

geom::isize
Display::find_closest_fullscreen_video_mode(geom::isize const& size)
{
  SDL_DisplayMode closest;
  if (!SDL_GetClosestFullscreenDisplayMode(SDL_GetPrimaryDisplay(),
                                           size.width(), size.height(),
                                           0.0f, false, &closest))
  {
    log_error("couldn't find video mode matching {}x{}: {}",
              size.width(), size.height(), SDL_GetError());
    return size;
  }
  else
  {
    return {closest.w, closest.h};
  }
}

std::vector<SDL_DisplayMode>
Display::get_fullscreen_video_modes()
{
  std::vector<SDL_DisplayMode> video_modes;

  int num_displays = 0;
  SDL_DisplayID* displays = SDL_GetDisplays(&num_displays);
  log_info("number of displays: {}", num_displays);

  for(int display = 0; display < num_displays; ++display)
  {
    int num_modes = 0;
    SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(displays[display], &num_modes);
    if (!modes)
    {
      log_error("failed to get display modes: {}", SDL_GetError());
      continue;
    }

    for (int i = 0; i < num_modes; ++i)
    {
      SDL_DisplayMode const& mode = *modes[i];
      log_debug("{}x{}@{} {}", mode.w, mode.h, mode.refresh_rate, SDL_GetPixelFormatName(mode.format));
      video_modes.push_back(mode);
    }
    SDL_free(modes);
  }
  SDL_free(displays);

  return video_modes;
}

} // namespace pingus

/* EOF */
