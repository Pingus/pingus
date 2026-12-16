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

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_DISPLAY_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_DISPLAY_HPP

#include <memory>
#include <vector>

#include <geom/rect.hpp>
#include <geom/size.hpp>

#include "engine/display/framebuffer_type.hpp"
#include "engine/display/ui_scale.hpp"

namespace pingus {

class Color;
class Framebuffer;
class SDLWindow;

class Display
{
private:
  static std::unique_ptr<SDLWindow> s_window;
  static std::unique_ptr<Framebuffer> s_framebuffer;
  static int s_requested_scale;
  static void update_layout();

public:
  static void flip_display();

  static int  get_width();
  static int  get_height();
  static geom::isize get_size();
  static geom::isize get_pixel_size();
  static UIScale get_ui_scale();
  static void set_ui_scale(int percent);

  /** @return true on success (does not throw on video-mode failure). */
  static bool create_window(FramebufferType framebuffer_type, geom::isize const& size, bool fullscreen, bool resizable);
  static void shutdown();
  static bool set_fullscreen(bool enabled, geom::isize resolution);
  static bool set_grab(bool enabled);
  static void sync_window_size();
  static void resize(geom::isize const& size);

  static bool is_fullscreen();
  static bool is_resizable();
  static bool has_grab();

  static Framebuffer* get_framebuffer();

  static std::vector<geom::isize> get_fullscreen_video_modes();

private:
  Display();
  Display (Display const&);
  Display& operator= (Display const&);
};

} // namespace pingus

#endif

/* EOF */
