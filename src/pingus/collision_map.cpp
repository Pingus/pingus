// Pingus - A free Lemmings clone
// Copyright (C) 1999 Ingo Ruhnke <grumbel@gmail.com>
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

#include "pingus/collision_map.hpp"

#include "util/snapshot.hpp"

#include "engine/display/drawing_context.hpp"
#include "engine/display/sprite.hpp"
#include "pingus/collision_mask.hpp"

namespace pingus {

CollisionMap::CollisionMap(int w, int h) :
  serial(0),
  width(w),
  height(h),
  colmap(new unsigned char[static_cast<size_t>(width * height)]),
  m_colmap_sprite(),
  m_colmap_sprite_serial()
{
  // Clear the colmap
  memset(colmap.get(), Groundtype::GP_NOTHING, sizeof(unsigned char) * static_cast<size_t>(width * height));
}

CollisionMap::~CollisionMap()
{
}

void
CollisionMap::snapshot(Snapshot& archive)
{
  // Doors, liquids and triggers can change collision without drawing.
  // Run-length encode the complete map separately from the visible tiles.
  size_t const size = static_cast<size_t>(width) * static_cast<size_t>(height);
  size_t offset = 0;
  while (offset < size)
  {
    uint32_t run = 0;
    if (!archive.reading())
    {
      uint8_t const type = colmap[offset];
      uint32_t count = 1;
      while (offset + count < size && count < (UINT32_MAX >> 4) && colmap[offset + count] == type)
        ++count;
      run = (count << 4) | type;
    }
    archive(run);
    uint32_t const length = run >> 4;
    uint8_t const type = run & 15;
    if (length == 0 || length > size - offset || type >= Groundtype::GP_OUTOFSCREEN)
      throw std::runtime_error("Invalid collision map in snapshot");
    if (archive.reading())
      std::fill_n(colmap.get() + offset, length, type);
    offset += length;
  }
  if (archive.reading()) ++serial;
}

int
CollisionMap::getpixel(int x, int y) const
{
  if (x >= 0 && x < width && y >= 0 && y < height) {
    return colmap[x + y * width];
  } else {
    return Groundtype::GP_OUTOFSCREEN;
  }
}

int
CollisionMap::getpixel_fast(int x, int y) const
{
  return colmap[x + y * width];
}

unsigned char*
CollisionMap::get_data()
{
  return colmap.get();
}

int
CollisionMap::get_height() const
{
  return height;
}

int
CollisionMap::get_width() const
{
  return width;
}

void
CollisionMap::remove(CollisionMask const& mask, int x_pos, int y_pos)
{
  ++serial;

  int swidth  = mask.get_width();
  int sheight = mask.get_height();
  uint8_t* buffer = mask.get_data();

  int start_x = std::max(0, -x_pos);
  int start_y = std::max(0, -y_pos);
  int end_x   = std::min(swidth,  width  - x_pos);
  int end_y   = std::min(sheight, height - y_pos);

  for (int y = start_y; y < end_y; ++y)
  {
    for (int x = start_x; x < end_x; ++x)
    {
      if (buffer[y*swidth + x])
      {
        uint8_t& pixel = colmap[(y+y_pos)*width + (x+x_pos)];
        if (pixel != Groundtype::GP_SOLID)
          pixel = Groundtype::GP_NOTHING;
      }
    }
  }
}

void
CollisionMap::put(int x, int y, Groundtype::GPType p)
{
  ++serial; // FIXME: Shouldn't be here but at a more heigher level function

  if (x >= 0 && x < width
      && y >= 0 && y < height)
  {
    colmap[x+y*width] = p;
  }
}

bool
CollisionMap::blit_allowed (int x, int y,  Groundtype::GPType gtype) const
{
  // FIXME: Inline me
  if (gtype == Groundtype::GP_BRIDGE)
  {
    int pixel = getpixel(x, y);
    return pixel == Groundtype::GP_NOTHING;
  }
  else
  {
    return true;
  }
}

// Puts a surface on the colmap
void
CollisionMap::put(CollisionMask const& mask, int sur_x, int sur_y, Groundtype::GPType pixel)
{
  // transparent groundpieces are only drawn on the gfx map, not on the colmap
  if (pixel == Groundtype::GP_TRANSPARENT)
    return;

  if ((sur_x > width) || (sur_y > height))
  {
    return;
  }

  // FIXME: This could be speed up quite a bit
  uint8_t* source = mask.get_data();
  for (int y = 0; y < mask.get_height(); ++y)
    for (int x = 0; x < mask.get_width(); ++x)
    {
      if (source[y * mask.get_width() + x])
        if (blit_allowed(x + sur_x, y + sur_y, pixel))
          put(x + sur_x, y + sur_y, pixel);
    }
}

void
CollisionMap::draw(DrawingContext& gc)
{
  if (serial != m_colmap_sprite_serial || !m_colmap_sprite)
  {
    m_colmap_sprite_serial = serial;

    Surface canvas(width, height);

    canvas.lock();
    unsigned char* buffer = canvas.get_data();

    const int red   = 0;
    const int green = 1;
    const int blue  = 2;
    const int alpha = 3;

    uint8_t trans = 220;

    for(int i = 0; i < (width * height); ++i)
    {
      switch(colmap[static_cast<size_t>(i)])
      {
        case Groundtype::GP_NOTHING:
          buffer[i * 4 + red  ] =   0;
          buffer[i * 4 + green] =   0;
          buffer[i * 4 + blue ] =   0;
          buffer[i * 4 + alpha] =   0;
          break;

        case Groundtype::GP_SOLID:
          buffer[i * 4 + red  ] = 100;
          buffer[i * 4 + green] = 100;
          buffer[i * 4 + blue ] = 100;
          buffer[i * 4 + alpha] = trans;
          break;

        case Groundtype::GP_BRIDGE:
          buffer[i * 4 + red  ] = 200;
          buffer[i * 4 + green] =   0;
          buffer[i * 4 + blue ] =   0;
          buffer[i * 4 + alpha] = trans;
          break;

        default:
          buffer[i * 4 + red  ] = 200;
          buffer[i * 4 + green] = 200;
          buffer[i * 4 + blue ] = 200;
          buffer[i * 4 + alpha] = trans;
          break;
      }
    }

    canvas.unlock();

    m_colmap_sprite = Sprite(canvas);
  }

  gc.draw(m_colmap_sprite, geom::ipoint(0, 0), 1000);
}

unsigned
CollisionMap::get_serial() const
{
  return serial;
}

} // namespace pingus

/* EOF */
