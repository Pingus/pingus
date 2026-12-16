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

#include "pingus/ground_map.hpp"

#include <stdexcept>

#include <logmich/log.hpp>

#include "engine/display/scene_context.hpp"
#include "math/vector2i.hpp"
#include "pingus/collision_map.hpp"
#include "util/snapshot.hpp"

namespace pingus {

class MapTile
{
private:
  Sprite   sprite;
  Surface  surface;
  bool sprite_needs_update;
  bool modified = false;

public:
  void mark_initial() { modified = false; }
  void snapshot(Snapshot& archive);

  MapTile();
  ~MapTile();

  void remove(Surface const&, int x, int y, int real_x, int real_y, GroundMap*);
  void put(Surface const&, int x, int y);

  Sprite const& get_sprite();
  Color get_pixel(int x, int y) const
  {
    return surface ? surface.get_pixel(x, y) : Color(0, 0, 0, 0);
  }
};

MapTile::MapTile() :
  sprite(),
  surface(),
  sprite_needs_update(false)
{
}

MapTile::~MapTile()
{
}

void
MapTile::snapshot(Snapshot& archive)
{
  archive(modified);
  if (!modified) return;

  // A fresh world already has all the original tiles. Store RGBA rows
  // only for tiles touched after startup, independent of texture uploads.
  int const size = globals::tile_size;
  if (archive.reading())
  {
    surface = Surface(size, size);
    sprite_needs_update = true;
  }
  for (int y = 0; y < size; ++y)
    archive.bytes(surface.get_data() + y * surface.get_pitch(), static_cast<size_t>(size) * 4);
}

void
MapTile::remove(Surface const& src, int x, int y,
                int real_x, int real_y, GroundMap* parent)
{
  if (surface)
  {
    parent->put_alpha_surface(surface, src, x, y, real_x, real_y);
    sprite_needs_update = modified = true;
  }
}

void
MapTile::put(Surface const& src, int x, int y)
{
  if (!surface)
    surface = Surface(globals::tile_size, globals::tile_size);

  surface.blit(src, x, y);
  sprite_needs_update = modified = true;
}

Sprite const&
MapTile::get_sprite()
{
  if (sprite_needs_update)
  {
    sprite_needs_update = false;
    return sprite = Sprite(surface);
  }
  else
  {
    return sprite;
  }
}

GroundMap::GroundMap(int width_, int height_) :
  colmap(),
  tiles(),
  width(width_),
  height(height_),
  tile_width(),
  tile_height()
{
  colmap.reset(new CollisionMap(width, height));

  tile_width  = width  / globals::tile_size;
  tile_height = height / globals::tile_size;

  // Checking that the map has the correct size, only multiples of
  // tile_size are allowed, anything else wouldn't fit very well on
  // the colmap
  if ((width % globals::tile_size) != 0)
    tile_width += 1;

  if ((height % globals::tile_size) != 0)
    tile_height += 1;

  // Allocating tile map
  tiles.resize(tile_width * tile_height);
  for(auto i = tiles.begin(); i != tiles.end(); ++i)
  {
    i->reset(new MapTile());
  }
}

GroundMap::~GroundMap(void)
{
}

void
GroundMap::mark_initial_terrain()
{
  for (auto& tile : tiles)
    tile->mark_initial();
}

void
GroundMap::snapshot(Snapshot& archive)
{
  archive.expect(width);
  archive.expect(height);
  archive.expect(globals::tile_size);
  colmap->snapshot(archive);
  for (auto& tile : tiles)
    tile->snapshot(archive);
}

void
GroundMap::draw_colmap(SceneContext& gc)
{
  colmap->draw(gc.color());
}

// Draws the map with a offset, needed for scrolling
void
GroundMap::draw(SceneContext& gc)
{
  geom::irect const& display = gc.color().get_world_clip_rect();

  if (globals::draw_collision_map)
    draw_colmap(gc);

  // Trying to calc which parts of the tilemap needs to be drawn
  int start_x = std::max(0, display.left() / globals::tile_size);
  int start_y = std::max(0, display.top()  / globals::tile_size);
  int tilemap_width  = display.width()  / globals::tile_size + 1;
  int tilemap_height = display.height() / globals::tile_size + 1;

  // drawing the stuff
  for (int x = start_x; x <= (start_x + tilemap_width) && x < tile_width; ++x)
    for (int y = start_y; y <= start_y + tilemap_height && y < tile_height; ++y)
    {
      if (get_tile(x, y)->get_sprite())
      {
        gc.color().draw(get_tile(x, y)->get_sprite(),
                        Vector2i(x * globals::tile_size, y * globals::tile_size));
      }
      else
      {
        if ((false))
        {
          gc.color().draw_fillrect(geom::irect(x * globals::tile_size,
                                        y * globals::tile_size,
                                        x * globals::tile_size + globals::tile_size,
                                        y * globals::tile_size + globals::tile_size),
                                   Color(255, 0, 0, 75));
        }
      }
    }
}

// Returns the width of the map, it is read directly from the *.psm file
int
GroundMap::get_width() const
{
  return width;
}

// Returns the height of the map, it is read directly from the *.psm file
int
GroundMap::get_height() const
{
  return height;
}

Color
GroundMap::get_pixel(int x, int y) const
{
  if (x < 0 || y < 0 || x >= width || y >= height)
    return Color(0, 0, 0, 0);

  int const size = globals::tile_size;
  return tiles[(y / size) * tile_width + (x / size)]->get_pixel(x % size, y % size);
}

void
GroundMap::remove(Surface const& sprovider, int x, int y)
{
  // Get the start tile and end tile
  int start_x = std::max(x / globals::tile_size, 0);
  int start_y = std::max(y / globals::tile_size, 0);
  int end_x   = std::min((x + sprovider.get_width()) / globals::tile_size,
                          (width - 1) / globals::tile_size);
  int end_y   = std::min((y + sprovider.get_height()) / globals::tile_size,
                          (height - 1) / globals::tile_size);

  for(int ix = start_x; ix <= end_x; ++ix)
    for(int iy = start_y; iy <= end_y; ++iy)
    {
      get_tile(ix, iy)->remove(sprovider,
                               x - (ix * globals::tile_size),
                               y - (iy * globals::tile_size), x, y, this);
    }
}

void
GroundMap::put_alpha_surface(Surface provider, Surface sprovider,
                             int x_pos, int y_pos, int real_x_arg, int real_y_arg)
{
  int const sbpp = SDL_BITSPERPIXEL(sprovider.get_surface()->format);
  if (sbpp != 8  &&
      sbpp != 24 &&
      sbpp != 32)
  {
    log_error("Image has wrong color depth: {}", sbpp);
    return;
  }

  int swidth  = sprovider.get_width();
  int twidth  = provider.get_width();

  int spitch = sprovider.get_pitch();
  int tpitch = provider.get_pitch();

  int start_x = std::max(0, -x_pos);
  int start_y = std::max(0, -y_pos);

  int end_x = std::min(swidth,  twidth  - x_pos);
  int end_y = std::min(sprovider.get_height(), provider.get_height() - y_pos);

  if (end_x - start_x <= 0 || end_y - start_y <= 0)
    return;

  provider.lock();
  sprovider.lock();

  Uint8* target_buf = provider.get_data();
  Uint8* source_buf = sprovider.get_data();
  if (sbpp == 32)
  {
    for (int y = start_y; y < end_y; ++y)
    {
      Uint8* tptr = target_buf + tpitch*(y+y_pos) + 4*(x_pos + start_x);
      Uint8* sptr = source_buf + spitch*y + 4*start_x;

      for (int x = start_x; x < end_x; ++x)
      {
        if (sptr[3] == 255 &&
            colmap->getpixel(real_x_arg+x, real_y_arg+y) != Groundtype::GP_SOLID)
        {
          tptr[3] = 0;
        }

        tptr += 4;
        sptr += 4;
      }
    }
  }
  else if (sbpp == 8)
  {
    auto const alpha = sprovider.get_palette_alpha();
    for (int y = start_y; y < end_y; ++y)
    {
      Uint8* tptr = target_buf + tpitch*(y+y_pos) + 4*(x_pos + start_x);
      Uint8* sptr = source_buf + spitch*y + start_x;

      for (int x = start_x; x < end_x; ++x)
      {
        if (alpha[*sptr] == 255 &&
            colmap->getpixel(real_x_arg+x, real_y_arg+y) != Groundtype::GP_SOLID)
        {
          tptr[3] = 0;
        }

        tptr += 4;
        sptr += 1;
      }
    }
  }
  else
  {
    // Opaque 24-bit surface.
    for (int y = start_y; y < end_y; ++y)
    {
      Uint8* tptr = target_buf + tpitch*(y+y_pos) + 4*(x_pos + start_x);

      for (int x = start_x; x < end_x; ++x)
      {
        if (colmap->getpixel(real_x_arg+x, real_y_arg+y) != Groundtype::GP_SOLID)
        {
          tptr[3] = 0;
        }

        tptr += 4;
      }
    }
  }

  sprovider.unlock();
  provider.unlock();
}

void
GroundMap::put(Surface const& source, int x, int y)
{
  // Get the start tile and end tile
  int start_x = std::max(0, x / globals::tile_size);
  int start_y = std::max(0, y / globals::tile_size);
  int end_x   = std::min(tile_width,  (x + source.get_width())  / globals::tile_size + 1);
  int end_y   = std::min(tile_height, (y + source.get_height()) / globals::tile_size + 1);

  //log_debug("GroundMap:put: " << source.get_width() << "x" << source.get_height());

  for(int ix = start_x; ix < end_x; ++ix)
    for(int iy = start_y; iy < end_y; ++iy)
    {
      get_tile(ix, iy)->put(source,
                            x - (ix * globals::tile_size), y - (iy * globals::tile_size));
    }
}

CollisionMap*
GroundMap::get_colmap(void)
{
  return colmap.get();
}

MapTile*
GroundMap::get_tile(int x, int y)
{
  return tiles[y * tile_width + x].get();
}

} // namespace pingus

/* EOF */
