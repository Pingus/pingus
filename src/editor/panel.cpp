// Pingus - A free Lemmings clone
// Copyright (C) 2007 Ingo Ruhnke <grumbel@gmail.com>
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

#include "editor/panel.hpp"

#include <utility>

#include "editor/gui_style.hpp"
#include "editor/icon_button.hpp"

namespace pingus::editor {

class PanelSeparator : public gui::Component
{
private:
  Sprite sprite;
  Vector2i pos;

public:
  PanelSeparator(Vector2i const& pos_) :
    sprite("core/editor/separator"),
    pos(pos_)
  {
  }

  void draw (DrawingContext& gc) override
  {
    gc.draw(sprite, pos);
  }

  int get_width() const { return sprite.get_width(); }
};

Panel::Panel(Rect const& rect_) :
  GroupComponent(rect_, false)
{
}

void
Panel::draw_background(DrawingContext& gc)
{
  GUIStyle::draw_raised_box(gc, rect);
}

gui::Component*
Panel::add_button(std::string const& image, TranslatableString const& tooltip,
                  std::function<void()> on_click, std::function<bool()> is_active)
{
  auto* button = create<IconButton>(IconButton::Style::Toolbar, pos, image, tooltip,
                                    std::move(on_click), std::move(is_active));
  pos += geom::ioffset(button->get_rect().width(), 0);
  return button;
}

gui::Component*
Panel::add_toggle_button(std::string const& image, TranslatableString const& tooltip,
                         gui::Component& target, std::function<void()> on_change)
{
  return add_button(image, tooltip, [&target, on_change = std::move(on_change)] {
    if (target.is_visible())
      target.hide();
    else
      target.show();

    if (on_change)
      on_change();
  }, [&target] { return target.is_visible(); });
}

void
Panel::add_separator()
{
  PanelSeparator* comp = create<PanelSeparator>(pos);
  pos += geom::ioffset(comp->get_width(), 0);
}

} // namespace pingus::editor

/* EOF */
