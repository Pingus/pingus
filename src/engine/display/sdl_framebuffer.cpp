// Pingus - A free Lemmings clone
// Copyright (C) 2008 Ingo Ruhnke <grumbel@gmail.com>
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

#include "engine/display/sdl_framebuffer.hpp"

#include "engine/display/drawing_context.hpp"
#include "engine/display/sdl_window.hpp"
#include <sstream>
#include <iostream>
#include <string>

#include <logmich/log.hpp>

#include "util/print.hpp"

#include "engine/display/sdl_framebuffer_surface_impl.hpp"

namespace pingus {

namespace {

class SDLFrameLayer final : public FrameLayer
{
public:
  SDLFrameLayer(SDL_Renderer* renderer, geom::isize size) :
    m_renderer(renderer),
    m_texture(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET,
                                size.width(), size.height()), SDL_DestroyTexture)
  {}

  bool capture(Framebuffer& target, DrawingContext& source)
  {
    auto* previous = SDL_GetRenderTarget(m_renderer);
    if (!m_texture || !SDL_SetTextureBlendMode(m_texture.get(), SDL_BLENDMODE_BLEND) ||
        !SDL_SetRenderTarget(m_renderer, m_texture.get()))
    {
      log_warn("Cannot capture SDL layer: {}", SDL_GetError());
      return false;
    }
    struct Restore
    {
      SDL_Renderer* renderer;
      SDL_Texture* texture;
      ~Restore() { SDL_SetRenderTarget(renderer, texture); }
    } restore{m_renderer, previous};
    SDL_SetRenderDrawColor(m_renderer, 0, 0, 0, 255);
    SDL_RenderClear(m_renderer);
    source.render(target, source.get_rect());
    return true;
  }

  void composite(Effect, float progress) const override
  {
    // The fallback renderer supports a uniform fade for both effects.
    SDL_SetTextureAlphaModFloat(m_texture.get(), 1.f - progress);
    SDL_RenderTexture(m_renderer, m_texture.get(), nullptr, nullptr);
  }

private:
  SDL_Renderer* m_renderer;
  std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)> m_texture;
};

SDL_Rect Intersection(SDL_Rect* r1, SDL_Rect* r2)
{
  SDL_Rect rect;
  rect.x = std::max(r1->x, r2->x);
  rect.y = std::max(r1->y, r2->y);
  int endx = std::min(r1->x + r1->w, r2->x + r2->w);
  rect.w = std::max(endx - rect.x, 0);
  int endy = std::min(r1->y + r1->h, r2->y + r2->h);
  rect.h = std::max(endy - rect.y, 0);
  return rect;
}

} // namespace

SDLFramebuffer::SDLFramebuffer() :
  m_size(),
  m_renderer(nullptr),
  cliprect_stack()
{
}

SDLFramebuffer::~SDLFramebuffer()
{
  SDL_DestroyRenderer(m_renderer);
}

FramebufferSurface
SDLFramebuffer::create_surface(Surface const& surface)
{
  return FramebufferSurface(new SDLFramebufferSurfaceImpl(m_renderer, surface.get_surface()));
}

std::unique_ptr<FrameLayer>
SDLFramebuffer::capture_layer(DrawingContext& source)
{
  auto layer = std::make_unique<SDLFrameLayer>(m_renderer, get_size());
  if (!layer->capture(*this, source)) return {};
  return layer;
}

Surface
SDLFramebuffer::make_screenshot() const
{
  int w;
  int h;
  if (!SDL_GetCurrentRenderOutputSize(m_renderer, &w, &h))
  {
    log_error("SDL_GetCurrentRenderOutputSize failed: {}", SDL_GetError());
    return Surface();
  }

  SDL_Surface* pixels = SDL_RenderReadPixels(m_renderer, nullptr);
  if (!pixels)
  {
    log_error("SDL_RenderReadPixels failed: {}", SDL_GetError());
    return Surface();
  }

  Surface screenshot(w, h);
  if (!SDL_ConvertPixels(pixels->w, pixels->h,
                         pixels->format, pixels->pixels, pixels->pitch,
                         SDL_PIXELFORMAT_ABGR8888,
                         screenshot.get_data(), screenshot.get_pitch()))
  {
    log_error("SDL_ConvertPixels failed: {}", SDL_GetError());
  }
  SDL_DestroySurface(pixels);
  return screenshot;
}

void
SDLFramebuffer::draw_surface_blits(FramebufferSurface const& surface,
                                   SurfaceBlit const* blits, std::size_t count)
{
  auto* impl = static_cast<SDLFramebufferSurfaceImpl*>(surface.get_impl());
  auto to_rect = [](geom::irect const& rect) -> SDL_FRect {
    return {static_cast<float>(rect.left()), static_cast<float>(rect.top()),
            static_cast<float>(rect.width()), static_cast<float>(rect.height())};
  };

  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  for (std::size_t i = 0; i < count; ++i)
  {
    SDL_FRect const src = to_rect(blits[i].srcrect);
    SDL_FRect const dst = to_rect(blits[i].dstrect);
    SDL_RenderTexture(m_renderer, impl->get_texture(), &src, &dst);
  }
}

void
SDLFramebuffer::draw_line_pixels(geom::ipoint const& pos1, geom::ipoint const& pos2, Color const& color)
{
  // FIXME: push render state
  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(m_renderer, color.r, color.g, color.b, color.a);
  SDL_RenderLine(m_renderer,
                 static_cast<float>(pos1.x()), static_cast<float>(pos1.y()),
                 static_cast<float>(pos2.x()), static_cast<float>(pos2.y()));
  // FIXME: pop render state
}

void
SDLFramebuffer::draw_rect_pixels(geom::irect const& rect_, Color const& color)
{
  geom::irect rect = geom::normalize(rect_);

  SDL_FRect sdl_rect;
  sdl_rect.x = static_cast<float>(rect.left());
  sdl_rect.y = static_cast<float>(rect.top());
  sdl_rect.w = static_cast<float>(rect.width());
  sdl_rect.h = static_cast<float>(rect.height());

  // FIXME: push render state
  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(m_renderer, color.r, color.g, color.b, color.a);
  SDL_RenderRect(m_renderer, &sdl_rect);
  // FIXME: pop render state
}

void
SDLFramebuffer::fill_rect_pixels(geom::irect const& rect_, Color const& color)
{
  geom::irect rect = geom::normalize(rect_);

  SDL_FRect sdl_rect;
  sdl_rect.x = static_cast<float>(rect.left());
  sdl_rect.y = static_cast<float>(rect.top());
  sdl_rect.w = static_cast<float>(rect.width());
  sdl_rect.h = static_cast<float>(rect.height());

  SDL_SetRenderDrawBlendMode(m_renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(m_renderer, color.r, color.g, color.b, color.a);
  SDL_RenderFillRect(m_renderer, &sdl_rect);
}

void
SDLFramebuffer::flip()
{
  SDL_RenderPresent(m_renderer);
}

void
SDLFramebuffer::update_rects(std::vector<geom::irect> const& /* rects */)
{
  flip();
}

geom::isize
SDLFramebuffer::get_size() const
{
  return m_size;
}

void
SDLFramebuffer::resize(geom::isize const& size)
{
  m_size = size;
}

bool
SDLFramebuffer::initialize(SDLWindow& window)
{
  SDL_GL_ResetAttributes();
  if (!window.open(0, true))
    return false;

  // Prefer software on KMSDRM handhelds — ACCELERATED often goes through EGL/GLES
  // and can fail with the same "EGL window surface" error as the GL path.
  SDL_ClearError();
  char const* drv = SDL_GetCurrentVideoDriver();
  bool prefer_sw = (drv && (std::string(drv) == "KMSDRM" || std::string(drv) == "kmsdrm"));
  if (prefer_sw)
  {
    m_renderer = SDL_CreateRenderer(window.handle(), SDL_SOFTWARE_RENDERER);
    if (!m_renderer)
    {
      print_err("SDLFramebuffer: software renderer failed ({}), trying the default",
                SDL_GetError());
      m_renderer = SDL_CreateRenderer(window.handle(), nullptr);
    }
  }
  else
  {
    m_renderer = SDL_CreateRenderer(window.handle(), nullptr);
    if (!m_renderer)
    {
      log_warn("default renderer failed ({}), trying software", SDL_GetError());
      m_renderer = SDL_CreateRenderer(window.handle(), SDL_SOFTWARE_RENDERER);
    }
  }
  if (!m_renderer)
  {
    print_err("SDLFramebuffer: SDL_CreateRenderer failed: {}", SDL_GetError());
    return false;
  }

  {
    char const* name = SDL_GetRendererName(m_renderer);
    print_err("SDLFramebuffer: renderer='{}'", name ? name : "(unknown)");
  }
  return true;
}

void
SDLFramebuffer::push_cliprect_pixels(geom::irect const& rect)
{
  SDL_Rect sdl_rect;
  sdl_rect.x = rect.left();
  sdl_rect.y = rect.top();
  sdl_rect.w = rect.width();
  sdl_rect.h = rect.height();

  if (!cliprect_stack.empty())
  {
    sdl_rect = Intersection(&cliprect_stack.back(), &sdl_rect);
  }

  cliprect_stack.push_back(sdl_rect);
  SDL_SetRenderClipRect(m_renderer, &cliprect_stack.back());
}

void
SDLFramebuffer::pop_cliprect()
{
  cliprect_stack.pop_back();
  if (cliprect_stack.empty())
    SDL_SetRenderClipRect(m_renderer, nullptr);
  else
    SDL_SetRenderClipRect(m_renderer, &cliprect_stack.back());
}

} // namespace pingus

/* EOF */
