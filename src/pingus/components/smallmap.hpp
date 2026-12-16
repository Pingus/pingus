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

#ifndef HEADER_PINGUS_PINGUS_COMPONENTS_SMALLMAP_HPP
#define HEADER_PINGUS_PINGUS_COMPONENTS_SMALLMAP_HPP

#include "engine/display/sprite.hpp"
#include "engine/gui/rect_component.hpp"
#include "math/vector2f.hpp"

namespace pingus {

class Playfield;
class Server;
class SmallMapImage;

/** This is the map that appears in the corner of the screen */
class SmallMap : public pingus::gui::RectComponent
{
private:
  Server*    server;
  Playfield* playfield;

  /** Graphic surface of the exit */
  Sprite exit_sur;

  /** Graphic surface of the entrance */
  Sprite entrance_sur;

  std::unique_ptr<SmallMapImage> image;

  /** Indicates whether the playfield should can be scrolled around depending
      on the position of the cursor in the small map */
  bool scroll_mode;

  bool has_focus;

  /** Pointer to the current GC, only valid inside draw() */
  DrawingContext* gc_ptr;

public:
  SmallMap(Server*, Playfield*, Rect const& rect);
  ~SmallMap() override;
  void cancel_drag() override { scroll_mode = false; }

  /*{ @name Stuff called from the GUIManager */
  void on_primary_button_press(int x, int y) override;
  void on_primary_button_release(int x, int y) override;
  void on_pointer_move(int x, int y) override;

  // Events
  void on_pointer_enter() override;
  void on_pointer_leave() override;

  bool is_at (int x, int y) override;
  bool mouse_over();

  void draw(DrawingContext& gc) override;
  void update(float delta) override;
  /*}*/

  /** draws a symbolic sprite onto the smallmap
      @param sprite the Sprite to draw, it will keep its original size
      @param pos the position to draw it in World COs, it will get
      recalculated to screen CO */
  void draw_sprite(Sprite const& sprite, Vector2f const& pos);

private:
  SmallMap (SmallMap const&);
  SmallMap& operator= (SmallMap const&);
};

} // namespace pingus

#endif

/* EOF */
