// Pingus - A free Lemmings clone
// Copyright (C) 2005 Ingo Ruhnke <grumbel@gmail.com>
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

#include "engine/display/surface.hpp"

#include <SDL3_image/SDL_image.h>
#include <stdexcept>
#include <format>

#include <logmich/log.hpp>
#include <geom/rect.hpp>

#include "engine/display/blitter.hpp"

namespace pingus {

class SurfaceImpl
{
public:
  SDL_Surface* surface;

  SurfaceImpl() :
    surface()
  {
  }

  SurfaceImpl(SDL_Surface* surface_) :
    surface(surface_)
  {
  }

  ~SurfaceImpl()
  {
    if (surface)
    {
      SDL_DestroySurface(surface);
    }
  }

private:
  SurfaceImpl(SurfaceImpl const&);
  SurfaceImpl& operator=(SurfaceImpl const&);
};

Surface::Surface() :
  impl()
{
}

Surface::Surface(std::shared_ptr<SurfaceImpl> impl_) :
  impl(std::move(impl_))
{
}

Surface::Surface(Pathname const& pathname) :
  impl()
{
  SDL_Surface* surface = IMG_Load(pathname.get_sys_path().c_str());
  // SDL3_image can leave 1-, 2- and 4-bit PNGs packed. Expand them before
  // cropping, rotating or reading masks, all of which address whole bytes.
  if (surface && SDL_ISPIXELFORMAT_INDEXED(surface->format) &&
      SDL_BITSPERPIXEL(surface->format) < 8)
  {
    SDL_Surface* unpacked = SDL_ConvertSurface(surface, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(surface);
    surface = unpacked;
  }

  if (!surface)
  {
    throw std::runtime_error(std::format("couldn't load {}\n  SDL_GetError: {}",
                                         pathname.get_sys_path(), SDL_GetError()));
  }
  else
  {
    impl.reset(new SurfaceImpl(surface));
  }
}

Surface::Surface(int width, int height, SDL_Palette* palette, int colorkey) :
  impl(new SurfaceImpl)
{
  impl->surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_INDEX8);
  if (colorkey != -1)
  {
    SDL_SetSurfaceColorKey(impl->surface, true, static_cast<Uint32>(colorkey));
  }

  SDL_SetSurfacePalette(impl->surface, palette);
}

Surface::Surface(int width, int height) :
  impl(new SurfaceImpl())
{
  impl->surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
  //SDL_FillRect(surface, NULL, SDL_MapRGBA(surface->format, 0, 0, 0, 0));
}

Surface::Surface(SDL_Surface* surface)
  : impl(new SurfaceImpl(surface))
{
}

Surface::~Surface()
{
}

void
Surface::blit(Surface src, int x_pos, int y_pos)
{
  if (!get_surface())
  {
    log_error("trying to blit to empty surface");
  }
  else if (!src.get_surface())
  {
    log_error("trying to blit with an empty surface");
  }
  else if (SDL_BYTESPERPIXEL(get_surface()->format) == 4 &&
           SDL_BYTESPERPIXEL(src.get_surface()->format) == 4 &&
           SDL_ISPIXELFORMAT_ALPHA(src.get_surface()->format))
  {
    // RGBA to RGBA blit
    int start_x = std::max(0, -x_pos);
    int start_y = std::max(0, -y_pos);

    int end_x = std::min(src.get_width(),  get_width()  - x_pos);
    int end_y = std::min(src.get_height(), get_height() - y_pos);

    // empty blit range
    if (end_x - start_x <= 0 || end_y - start_y <= 0)
      return;

    lock();
    src.lock();

    int tpitch  = get_pitch();
    uint8_t* tdata = get_data();

    int spitch = src.get_pitch();
    uint8_t* sdata = src.get_data();

    SDL_PixelFormatDetails const* sfmt = SDL_GetPixelFormatDetails(src.get_surface()->format);

    const uint32_t srmask = sfmt->Rmask;
    const uint32_t sgmask = sfmt->Gmask;
    const uint32_t sbmask = sfmt->Bmask;
    const uint32_t samask = sfmt->Amask;

    const uint8_t srshift = sfmt->Rshift;
    const uint8_t sgshift = sfmt->Gshift;
    const uint8_t sbshift = sfmt->Bshift;
    const uint8_t sashift = sfmt->Ashift;

    for(int y = start_y; y < end_y; ++y)
    {
      uint8_t*  tptr = tdata + tpitch * (y + y_pos) + 4 * (x_pos + start_x);
      uint32_t* sptr = reinterpret_cast<uint32_t*>(sdata + spitch * y + 4 * start_x);

      for(int x = start_x; x < end_x; ++x)
      {
        const uint8_t red   = static_cast<uint8_t>((*sptr & srmask) >> srshift);
        const uint8_t green = static_cast<uint8_t>((*sptr & sgmask) >> sgshift);
        const uint8_t blue  = static_cast<uint8_t>((*sptr & sbmask) >> sbshift);
        const uint8_t alpha = static_cast<uint8_t>((*sptr & samask) >> sashift);

        if (alpha == 255)
        {
          // opaque blit
          tptr[0] = red;
          tptr[1] = green;
          tptr[2] = blue;
          tptr[3] = alpha;
        }
        else if (alpha == 0)
        {
          // do nothing
        }
        else
        {
          // alpha blend
          uint8_t outa = static_cast<uint8_t>((alpha + (tptr[3] * (255 - alpha)) / 255));

          if (outa == 0)
          {
            tptr[0] = 0;
            tptr[1] = 0;
            tptr[2] = 0;
            tptr[3] = 0;
          }
          else
          {
            tptr[0] = static_cast<uint8_t>(((red   * alpha + tptr[0] * tptr[3] * (255 - alpha) / 255) / outa));
            tptr[1] = static_cast<uint8_t>(((green * alpha + tptr[1] * tptr[3] * (255 - alpha) / 255) / outa));
            tptr[2] = static_cast<uint8_t>(((blue  * alpha + tptr[2] * tptr[3] * (255 - alpha) / 255) / outa));

            tptr[3] = outa;
          }
        }

        tptr += 4;
        sptr += 1;
      }
    }

    src.unlock();
    unlock();
  }
  else
  {
    SDL_Rect dstrect;

    dstrect.x = x_pos;
    dstrect.y = y_pos;
    dstrect.w = src.get_width();
    dstrect.h = src.get_height();

    SDL_BlitSurface(src.get_surface(), nullptr, get_surface(), &dstrect);
  }
}

void
Surface::lock() // NOLINT
{
  SDL_LockSurface(get_surface());
}

void
Surface::unlock() // NOLINT
{
  SDL_UnlockSurface(get_surface());
}

uint8_t*
Surface::get_data() const
{
  return static_cast<uint8_t*>(get_surface()->pixels);
}

geom::isize
Surface::get_size()  const
{
  if (get_surface())
    return geom::isize(impl->surface->w, impl->surface->h);
  else
    return geom::isize();
}

int
Surface::get_width()  const
{
  if (get_surface())
    return get_surface()->w;
  else
    return 0;
}

int
Surface::get_height() const
{
  if (get_surface())
    return get_surface()->h;
  else
    return 0;
}

int
Surface::get_pitch() const
{
  if (get_surface())
    return get_surface()->pitch;
  else
    return 0;
}

SDL_Surface*
Surface::get_surface() const
{
  return impl ? impl->surface : nullptr;
}

Surface::operator bool() const
{
  return impl ? impl->surface != nullptr : false;
}

Color
Surface::get_pixel(int x, int y) const
{
  int const bytes_per_pixel = SDL_BYTESPERPIXEL(get_surface()->format);
  Uint8 *p = static_cast<Uint8 *>(get_surface()->pixels) + y * get_surface()->pitch + x * bytes_per_pixel;
  Uint32 pixel;

  SDL_Palette* palette = SDL_GetSurfacePalette(impl->surface);

  switch(bytes_per_pixel)
  {
    case 1:
      {
        pixel = *p;

        if (palette)
        {
          Uint32 colorkey;
          if (SDL_GetSurfaceColorKey(impl->surface, &colorkey) &&
              pixel == colorkey)
          {
            return Color(0,0,0,0);
          }
          else if (static_cast<int>(pixel) < palette->ncolors)
          {
            SDL_Color c = palette->colors[pixel];
            return Color(c.r, c.g, c.b, c.a);
          }
          else
          {
            return Color(0,0,0,255);
          }
        }
      }
      break;

    case 2: /* This will cause some problems ... */
      pixel = *reinterpret_cast<Uint16*>(p);
      break;

    case 3:
      pixel = static_cast<Uint32>(p[0] | p[1] << 8 | p[2] << 16);
      break;

    case 4:
      pixel = *reinterpret_cast<Uint32*>(p);
      break;

    default:
      pixel = 0;       /* shouldn't happen, but avoids warnings */
      break;
  }

  Color color;
  SDL_GetRGBA(pixel, SDL_GetPixelFormatDetails(get_surface()->format), palette,
              &color.r, &color.g, &color.b, &color.a);
  return color;
}

Surface
Surface::mod(ResourceModifier::Enum modifier)
{
  switch(modifier)
  {
    case ResourceModifier::ROT0:
      return this->clone();

    case ResourceModifier::ROT90:
      return Blitter::rotate_90(*this);

    case ResourceModifier::ROT180:
      return Blitter::rotate_180(*this);

    case ResourceModifier::ROT270:
      return Blitter::rotate_270(*this);

    case ResourceModifier::ROT0FLIP:
      return Blitter::flip_horizontal(*this);

    case ResourceModifier::ROT90FLIP:
      return Blitter::rotate_90_flip(*this);

    case ResourceModifier::ROT180FLIP:
      return Blitter::rotate_180_flip(*this);

    case ResourceModifier::ROT270FLIP:
      return Blitter::rotate_270_flip(*this);

    default:
      log_error("Surface: unhandled modifier: {}", ResourceModifier::to_string(modifier));
      return *this;
  }
}

Surface
Surface::scale(int w, int h)
{
  return Surface(std::make_shared<SurfaceImpl>(Blitter::scale_surface(impl->surface, w, h)));
}

Surface
Surface::clone() const
{
  SDL_Surface* new_surface = Blitter::create_surface_from_format(impl->surface,
                                                                 impl->surface->w, impl->surface->h);
  SDL_BlendMode blend_mode;
  SDL_GetSurfaceBlendMode(impl->surface, &blend_mode);

  SDL_SetSurfaceBlendMode(impl->surface, SDL_BLENDMODE_NONE);
  SDL_BlitSurface(impl->surface, nullptr, new_surface, nullptr);

  SDL_SetSurfaceBlendMode(impl->surface, blend_mode);

  return Surface(std::shared_ptr<SurfaceImpl>(new SurfaceImpl(new_surface)));
}

Surface
Surface::subsection(geom::irect const& rect) const
{
  assert(rect.left()  >= 0);
  assert(rect.top()   >= 0);
  assert(rect.right() <= impl->surface->w);
  assert(rect.top()   <= impl->surface->h);

  SDL_Surface* new_surface
    = Blitter::create_surface_from_format(impl->surface,
                                          rect.width(),
                                          rect.height());

  SDL_LockSurface(impl->surface);
  SDL_LockSurface(new_surface);
  for(int y = 0; y < new_surface->h; ++y)
  {
    memcpy(static_cast<uint8_t*>(new_surface->pixels)
           + (y * new_surface->pitch),
           static_cast<uint8_t*>(impl->surface->pixels)
           + (impl->surface->pitch * (y + rect.top()))
           + rect.left() * SDL_BYTESPERPIXEL(impl->surface->format),
           static_cast<size_t>(new_surface->pitch));
  }
  SDL_UnlockSurface(new_surface);
  SDL_UnlockSurface(impl->surface);

  return Surface(std::shared_ptr<SurfaceImpl>(new SurfaceImpl(new_surface)));
}

void
Surface::fill(Color const& color)
{
  if (color.a == 0)
  {
    // fill wouldn't change the surface, so ignore it
  }
  else
  {
    if (SDL_BYTESPERPIXEL(impl->surface->format) == 4)
    {
      SDL_LockSurface(impl->surface);
      uint8_t* pixels = static_cast<uint8_t*>(impl->surface->pixels);
      for(int y = 0; y < impl->surface->h; ++y)
      {
        for(int x = 0; x < impl->surface->w; ++x)
        {
          uint8_t* p = pixels + y * impl->surface->pitch + 4*x;

          p[0] = static_cast<uint8_t>(std::min(255, ((255 - color.a) * p[0] + color.a * color.r) / 255));
          p[1] = static_cast<uint8_t>(std::min(255, ((255 - color.a) * p[1] + color.a * color.g) / 255));
          p[2] = static_cast<uint8_t>(std::min(255, ((255 - color.a) * p[2] + color.a * color.b) / 255));
        }
      }
      SDL_UnlockSurface(impl->surface);
    }
    else if (SDL_BYTESPERPIXEL(impl->surface->format) == 3)
    {
      SDL_LockSurface(impl->surface);
      uint8_t* pixels = static_cast<uint8_t*>(impl->surface->pixels);
      for(int y = 0; y < impl->surface->h; ++y)
      {
        for(int x = 0; x < impl->surface->w; ++x)
        {
          uint8_t* p = pixels + y * impl->surface->pitch + 3*x;

          p[0] = static_cast<uint8_t>(std::min(255, ((255 - color.a) * p[0] + color.a * color.r) / 255));
          p[1] = static_cast<uint8_t>(std::min(255, ((255 - color.a) * p[1] + color.a * color.g) / 255));
          p[2] = static_cast<uint8_t>(std::min(255, ((255 - color.a) * p[2] + color.a * color.b) / 255));
        }
      }
      SDL_UnlockSurface(impl->surface);
    }
    else
    {
      log_error("unsupported BytesPerPixel format: {}", SDL_BYTESPERPIXEL(impl->surface->format));
    }
  }
}

Surface
Surface::convert_to_rgba() const
{
  SDL_Surface* surface = Blitter::create_surface_rgba(impl->surface->w, impl->surface->h);
  SDL_BlitSurface(impl->surface, nullptr, surface, nullptr);
  return Surface(surface);
}

Surface
Surface::convert_to_rgb() const
{
  SDL_Surface* surface = Blitter::create_surface_rgb(impl->surface->w, impl->surface->h);
  SDL_BlitSurface(impl->surface, nullptr, surface, nullptr);
  return Surface(surface);
}

bool
Surface::has_colorkey() const
{
  return SDL_SurfaceHasColorKey(impl->surface);
}

bool
Surface::is_indexed() const
{
  return SDL_GetSurfacePalette(impl->surface) != nullptr;
}

std::array<uint8_t, 256>
Surface::get_palette_alpha() const
{
  std::array<uint8_t, 256> alpha{};
  SDL_Palette const* palette = SDL_GetSurfacePalette(impl->surface);
  if (palette)
  {
    int const count = std::min(palette->ncolors, static_cast<int>(alpha.size()));
    for (int i = 0; i < count; ++i)
      alpha[i] = palette->colors[i].a;

    Uint32 key;
    if (SDL_GetSurfaceColorKey(impl->surface, &key) && key < alpha.size())
      alpha[key] = 0;
  }
  return alpha;
}

void
Surface::print(std::ostream& out)
{
  SDL_PixelFormatDetails const* fmt = SDL_GetPixelFormatDetails(impl->surface->format);
  out << std::format("Pointer: 0x{:p}\n"
                     "Format:  {}\n"
                     "Rmask:   0x{:08x}\n"
                     "Gmask:   0x{:08x}\n"
                     "Bmask:   0x{:08x}\n"
                     "Amask:   0x{:08x}\n"
                     "Flags:   0x{:08x}\n"
                     "Palette: 0x{:p}\n"
                     "BitsPerPixel: {:d}\n",
                     static_cast<void*>(impl->surface),
                     SDL_GetPixelFormatName(impl->surface->format),
                     fmt->Rmask,
                     fmt->Gmask,
                     fmt->Bmask,
                     fmt->Amask,
                     static_cast<Uint32>(impl->surface->flags),
                     static_cast<void*>(SDL_GetSurfacePalette(impl->surface)),
                     static_cast<int>(fmt->bits_per_pixel));

  Uint32 colorkey;
  if (SDL_GetSurfaceColorKey(impl->surface, &colorkey))
  {
    out << "Colorkey: " << std::format("0x{:08x}", colorkey) << std::endl;
  }
  else
  {
    out << "Colorkey: <none>" << std::endl;
  }

  Uint8 alpha;
  if (SDL_GetSurfaceAlphaMod(impl->surface, &alpha))
  {
    out << "Alpha: " << static_cast<int>(alpha) << std::endl;
  }
  else
  {
    out << "Alpha: <none>" << std::endl;
  }

  if ((false))
  {
    SDL_LockSurface(impl->surface);
    Uint8* pixels = static_cast<Uint8*>(impl->surface->pixels);
    for(int i = 0; i < impl->surface->pitch * impl->surface->h; i += 4)
      out << std::format("({:3d} {:3d} {:3d} {:3d}) ",
                         static_cast<int>(pixels[i+0]),
                         static_cast<int>(pixels[i+1]),
                         static_cast<int>(pixels[i+2]),
                         static_cast<int>(pixels[i+3]));
    out << std::endl;
    SDL_UnlockSurface(impl->surface);
  }
}

} // namespace pingus

/* EOF */
