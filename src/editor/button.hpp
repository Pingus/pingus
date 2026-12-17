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

#ifndef HEADER_PINGUS_EDITOR_BUTTON_HPP
#define HEADER_PINGUS_EDITOR_BUTTON_HPP

#include "util/signal.hpp"

#include "engine/gui/rect_component.hpp"
#include "pingus/translatable_string.hpp"

namespace pingus::editor {

class Button : public gui::RectComponent
{
private:
  TranslatableString text;
  bool mouse_over;
  bool mouse_down;
  bool enabled;

public:
  Button(Rect const& rect, TranslatableString const& text);

  void draw (DrawingContext& gc) override;
  void update (float delta) override;
  void update_layout() override {}

  void set_text(TranslatableString const& text);

  void on_pointer_enter() override;
  void on_pointer_leave() override;
  void cancel_drag() override { mouse_down = false; }
  void on_primary_button_press(int x, int y) override;
  void on_primary_button_release(int x, int y) override;

  void enable()  { enabled = true; }
  void disable() { enabled = false; }

  Signal<void()> on_click;

private:
  Button (Button const&);
  Button& operator= (Button const&);
};

} // namespace pingus::editor

#endif

/* EOF */
