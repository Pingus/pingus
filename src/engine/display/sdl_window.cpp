// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine/display/sdl_window.hpp"

#include <algorithm>
#include <string_view>

#include <SDL3_image/SDL_image.h>
#include <logmich/log.hpp>

#include "util/pathname.hpp"

namespace pingus {

SDLWindow::SDLWindow(geom::isize size, bool fullscreen_, bool resizable_) :
  m_size(size),
  m_fullscreen(fullscreen_),
  m_resizable(resizable_)
{
}

SDLWindow::~SDLWindow()
{
  if (m_owned && m_window)
    SDL_DestroyWindow(m_window);
}

bool
SDLWindow::open(SDL_WindowFlags flags, bool allow_windowed_fallback)
{
  auto const create = [&](geom::isize size, SDL_WindowFlags options) {
    SDL_ClearError();
    m_window = SDL_CreateWindow("Pingus " PROJECT_VERSION, size.width(), size.height(), options);
    if (!m_window)
      log_warn("SDL_CreateWindow {}x{} flags={}: {}", size.width(), size.height(), options, SDL_GetError());
  };

  if (m_resizable)
    flags |= SDL_WINDOW_RESIZABLE;
  if (m_fullscreen)
  {
    auto size = m_size;
    // KMSDRM needs an EGL surface matching the panel from the outset.
    auto const* driver = SDL_GetCurrentVideoDriver();
    if (driver && SDL_strcasecmp(driver, "kmsdrm") == 0)
    {
      if (auto const* mode = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()))
        size = {mode->w, mode->h};
    }
    create(size, flags | SDL_WINDOW_FULLSCREEN);
  }
#ifdef ANDROID
  if (!m_window && std::string_view(SDL_GetError()).find("Android only supports one window") != std::string_view::npos)
  {
    m_window = SDL_GetWindowFromID(1);
    m_owned = false;
  }
#endif
  if (!m_window && (!m_fullscreen || allow_windowed_fallback))
  {
    create(m_size, flags);
    if (!m_window && m_resizable)
      create(m_size, flags & ~SDL_WINDOW_RESIZABLE);
  }
  if (!m_window)
    return false;

  if (auto* icon = IMG_Load(Pathname("images/icons/pingus.png").get_sys_path().c_str()))
  {
    SDL_SetWindowIcon(m_window, icon);
    SDL_DestroySurface(icon);
  }
#ifndef ANDROID
  if (m_resizable && !SDL_SetWindowMinimumSize(m_window, 640, 480))
    log_warn("Cannot set minimum window size: {}", SDL_GetError());
  // On Android this would immediately show the on-screen keyboard.
  if (!SDL_StartTextInput(m_window))
    log_warn("Cannot enable text input: {}", SDL_GetError());
#endif
  return true;
}

geom::isize
SDLWindow::sync_pixel_size()
{
  int w = 0;
  int h = 0;
#ifdef PINGUS_EMSCRIPTEN
  // SDL follows the CSS box even below the window minimum on the web.
  // Keep the 4:3 menu usable and let SDL scale pointer events from CSS
  // coordinates into the backing store.
  if (SDL_GetWindowSize(m_window, &w, &h) && w > 0 && h > 0 &&
      (w < 800 || h < 600) && !SDL_SetWindowSize(m_window, 800, 600))
    log_warn("Cannot set canvas resolution: {}", SDL_GetError());
#endif
  if (!SDL_GetWindowSizeInPixels(m_window, &w, &h) || w <= 0 || h <= 0)
    SDL_GetWindowSize(m_window, &w, &h);
  return {w, h};
}

bool
SDLWindow::fullscreen() const
{
  return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_FULLSCREEN) != 0;
}

bool
SDLWindow::resizable() const
{
  return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_RESIZABLE) != 0;
}

bool
SDLWindow::set_fullscreen(bool enabled, geom::isize resolution)
{
  if (enabled)
  {
    SDL_DisplayMode mode{};
    bool const exclusive = resolution.width() > 0 && resolution.height() > 0;
    if (exclusive && !SDL_GetClosestFullscreenDisplayMode(SDL_GetDisplayForWindow(m_window),
                                                           resolution.width(), resolution.height(),
                                                           0.0f, false, &mode))
    {
      log_error("Cannot select fullscreen resolution: {}", SDL_GetError());
      return false;
    }
    // A null mode is desktop fullscreen and leaves the monitor mode alone.
    if (!SDL_SetWindowFullscreenMode(m_window, exclusive ? &mode : nullptr))
    {
      log_error("Cannot apply fullscreen resolution: {}", SDL_GetError());
      return false;
    }
  }

  // SDL restores the windowed geometry. Setting its size while fullscreen
  // would overwrite the dimensions we want to return to.
  if (enabled != fullscreen() && !SDL_SetWindowFullscreen(m_window, enabled))
  {
    log_error("Cannot toggle fullscreen: {}", SDL_GetError());
    return false;
  }
  return true;
}

std::vector<geom::isize>
SDLWindow::fullscreen_sizes() const
{
  std::vector<geom::isize> sizes;
  int count = 0;
  auto** modes = SDL_GetFullscreenDisplayModes(SDL_GetDisplayForWindow(m_window), &count);
  if (!modes)
  {
    log_warn("Cannot list fullscreen modes: {}", SDL_GetError());
    return sizes;
  }
  for (int i = 0; i < count; ++i)
  {
    geom::isize const size(modes[i]->w, modes[i]->h);
    if (std::ranges::find(sizes, size) == sizes.end())
      sizes.push_back(size);
  }
  SDL_free(modes);
  return sizes;
}

bool
SDLWindow::has_grab() const
{
  return SDL_GetWindowMouseGrab(m_window);
}

bool
SDLWindow::set_grab(bool enabled)
{
  if (!SDL_SetWindowMouseGrab(m_window, enabled))
  {
    log_warn("Cannot change mouse grab: {}", SDL_GetError());
    return false;
  }
  return true;
}

} // namespace pingus
