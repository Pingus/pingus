// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_SDL_WINDOW_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_SDL_WINDOW_HPP

#include <vector>

#include <SDL3/SDL.h>
#include <geom/size.hpp>

namespace pingus {

/** Owns the native window independently of the rendering context. */
class SDLWindow
{
public:
  SDLWindow(geom::isize size, bool fullscreen, bool resizable);
  ~SDLWindow();
  SDLWindow(SDLWindow const&) = delete;
  SDLWindow& operator=(SDLWindow const&) = delete;

  bool open(SDL_WindowFlags flags, bool allow_windowed_fallback);
  SDL_Window* handle() const { return m_window; }
  geom::isize pixel_size() const;
  bool fullscreen() const;
  bool resizable() const;
  bool set_fullscreen(bool enabled, geom::isize resolution);
  std::vector<geom::isize> fullscreen_sizes() const;
  bool has_grab() const;
  bool set_grab(bool enabled);

private:
  SDL_Window* m_window = nullptr;
  bool m_owned = true;
  geom::isize m_size;
  bool m_fullscreen;
  bool m_resizable;
};

} // namespace pingus

#endif
