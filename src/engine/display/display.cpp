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

#include <cassert>

#include "engine/display/sdl_framebuffer.hpp"
#include "engine/display/sdl_window.hpp"
#include "engine/screen/screen_manager.hpp"
#include "engine/display/opengl/opengl_framebuffer.hpp"
#include "engine/display/null_framebuffer.hpp"

namespace pingus {

std::unique_ptr<SDLWindow> Display::s_window;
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
Display::sync_window_size()
{
  // More than one resize event can be queued for the same window.
  if (s_window)
    resize(s_window->sync_pixel_size());
}

void
Display::resize(geom::isize const& size)
{
  if (size.width() <= 0 || size.height() <= 0 || size == get_pixel_size())
    return;
  s_framebuffer->resize(size);
  update_layout();
}

bool
Display::is_fullscreen()
{
  return s_window && s_window->fullscreen();
}

bool
Display::is_resizable()
{
  return s_window && s_window->resizable();
}

bool
Display::has_grab()
{
  return s_window && s_window->has_grab();
}

bool
Display::set_grab(bool enabled)
{
  return s_window && s_window->set_grab(enabled);
}

bool
Display::create_window(FramebufferType type, geom::isize const& size, bool fullscreen, bool resizable)
{
  assert(!s_framebuffer);
  print_err("Display: {} {}x{} fullscreen={} resizable={}",
            FramebufferType_to_string(type), size.width(), size.height(), fullscreen, resizable);

  // Only publish the pair after initialization succeeds. Destroy a failed
  // backend before its window so a subsequent attempt starts cleanly.
  std::unique_ptr<SDLWindow> window;
  if (type != FramebufferType::NULL_FRAMEBUFFER)
    window = std::make_unique<SDLWindow>(size, fullscreen, resizable);

  switch (type)
  {
    case FramebufferType::OPENGL:
    {
      auto fb = std::make_unique<OpenGLFramebuffer>();
      if (!fb->initialize(*window))
        return false;
      s_framebuffer = std::move(fb);
      break;
    }
    case FramebufferType::SDL:
    {
      auto fb = std::make_unique<SDLFramebuffer>();
      if (!fb->initialize(*window))
        return false;
      s_framebuffer = std::move(fb);
      break;
    }
    case FramebufferType::NULL_FRAMEBUFFER:
      s_framebuffer = std::make_unique<NullFramebuffer>();
      break;
  }
  s_window = std::move(window);
  s_framebuffer->resize(s_window ? s_window->sync_pixel_size() : size);
  update_layout();
  return true;
}

void
Display::shutdown()
{
  s_framebuffer.reset();
  s_window.reset();
}

bool
Display::set_fullscreen(bool enabled, geom::isize resolution)
{
  if (!s_window || !s_window->set_fullscreen(enabled, resolution))
    return false;

  // Some drivers resize immediately. Others report a pixel-size event later.
  sync_window_size();
  return true;
}

Framebuffer*
Display::get_framebuffer()
{
  return s_framebuffer.get();
}

std::vector<geom::isize>
Display::get_fullscreen_video_modes()
{
  return s_window ? s_window->fullscreen_sizes() : std::vector<geom::isize>{};
}

} // namespace pingus

/* EOF */
