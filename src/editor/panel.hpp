// Pingus - A free Lemmings clone
// Copyright (C) 2007 Jason Green <jave27@gmail.com>,
//                    Ingo Ruhnke <grumbel@gmail.com>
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

#ifndef HEADER_PINGUS_EDITOR_PANEL_HPP
#define HEADER_PINGUS_EDITOR_PANEL_HPP

#include <functional>
#include <string>

#include "engine/gui/group_component.hpp"
#include "pingus/translatable_string.hpp"

namespace pingus::editor {

class Panel : public gui::GroupComponent
{
public:
  explicit Panel(Rect const& rect);

  void draw_background(DrawingContext& gc) override;

  gui::Component* add_button(std::string const& image, TranslatableString const& tooltip,
                             std::function<void()> on_click, std::function<bool()> is_active = {});
  gui::Component* add_toggle_button(std::string const& image, TranslatableString const& tooltip,
                                    gui::Component& target, std::function<void()> on_change = {});
  void add_separator();

private:
  Vector2i pos{2, 2};
};

} // namespace pingus::editor

#endif
