// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_COMPONENTS_LEVEL_LIST_HPP
#define HEADER_PINGUS_PINGUS_COMPONENTS_LEVEL_LIST_HPP

#include "engine/display/drawing_context.hpp"
#include "engine/display/sprite.hpp"
#include "engine/gui/list_scroll.hpp"
#include "engine/gui/rect_component.hpp"
#include "engine/gui/surface_button.hpp"

namespace pingus {

/** Scrolling rows on the 680 pixel wide blackboard of the level menus. */
class LevelList : public gui::RectComponent
{
private:
  static constexpr int arrow_height = 48;
  static constexpr int track_margin = arrow_height + 8;
  geom::ipoint pointer{-1, -1};
  Sprite rail;
  Sprite thumb;
  Sprite thumb_hover;

protected:
  int const item_height;
  Rect const list_rect;
  Rect const track;
  gui::ListScroll scroll;

  LevelList(int left, int top, int height, int visible) :
    item_height(height),
    list_rect(left, top, 590, top + visible * height),
    track(620, top + track_margin, 656, list_rect.bottom() - track_margin),
    scroll(visible, track.height())
  {}

  virtual void draw_list(DrawingContext& gc) = 0;
  virtual void select(int index) = 0;

  void reset_list(int count);

  int hovered_index() const
  {
    if (scroll.dragging() || !geom::contains(list_rect, pointer)) return -1;
    int const index = scroll.first() + (pointer.y() - list_rect.top()) / item_height;
    return index < scroll.end() ? index : -1;
  }

public:
  void scroll_by(int rows) { scroll.scroll(rows); }
  void wheel(float delta) { scroll.wheel(delta); }

  void position_arrows(gui::SurfaceButton& up, gui::SurfaceButton& down) const
  {
    if (scroll.scrollable())
    {
      up.set_pos(rect.left() + track.left(), rect.top() + list_rect.top());
      down.set_pos(rect.left() + track.left(), rect.top() + list_rect.bottom() - arrow_height);
      up.show();
      down.show();
    }
    else
    {
      up.hide();
      down.hide();
    }
  }

  void draw(DrawingContext& gc) override
  {
    gc.push_modelview();
    gc.translate(rect.left(), rect.top());
    draw_list(gc);

    if (scroll.scrollable())
    {
      int const x = track.left() + (track.width() - rail.get_width()) / 2;
      int const top = track.top() + scroll.thumb_top();
      int const bottom = top + scroll.thumb_height();
      bool const hovered = geom::contains(track, pointer) && pointer.y() >= top && pointer.y() < bottom;
      gc.draw(rail, Vector2i(x, track.top()));
      gc.draw(hovered || scroll.dragging() ? thumb_hover : thumb, Vector2i(x, top));
    }
    gc.pop_modelview();
  }

  void on_pointer_leave() override
  {
    pointer = geom::ipoint(-1, -1);
  }

  void on_pointer_move(int x, int y) override
  {
    pointer = geom::ipoint(x - rect.left(), y - rect.top());
    if (scroll.dragging())
      scroll.drag(pointer.y() - track.top());
  }

  void cancel_drag() override { scroll.release(); }
  void on_primary_button_press(int x, int y) override
  {
    on_pointer_move(x, y);
    if (geom::contains(track, pointer))
      scroll.press(pointer.y() - track.top());
    else if (int const index = hovered_index(); index >= 0)
      select(index);
  }

  void on_primary_button_release(int x, int y) override
  {
    scroll.release();
    on_pointer_move(x, y);
  }
};

} // namespace pingus

#endif
