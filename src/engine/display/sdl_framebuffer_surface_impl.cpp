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

#include "engine/display/sdl_framebuffer_surface_impl.hpp"

namespace pingus {

SDLFramebufferSurfaceImpl::SDLFramebufferSurfaceImpl(SDL_Renderer* renderer, SDL_Surface* src) :
  m_texture(SDL_CreateTextureFromSurface(renderer, src)),
  m_width(src->w),
  m_height(src->h)
{
  if (m_texture)
  {
    // Match OpenGL and avoid sampling neighboring frames in sprite sheets.
    SDL_SetTextureScaleMode(m_texture, SDL_SCALEMODE_NEAREST);

    // Indexed menu layers can carry transparency in their palette even
    // when the scaled SDL surface defaults to SDL_BLENDMODE_NONE.
    if (SDL_ISPIXELFORMAT_INDEXED(src->format))
      SDL_SetTextureBlendMode(m_texture, SDL_BLENDMODE_BLEND);
  }
}

SDLFramebufferSurfaceImpl::~SDLFramebufferSurfaceImpl()
{
  SDL_DestroyTexture(m_texture);
}

} // namespace pingus

/* EOF */
