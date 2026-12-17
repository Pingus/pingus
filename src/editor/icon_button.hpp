// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_EDITOR_ICON_BUTTON_HPP
#define HEADER_PINGUS_EDITOR_ICON_BUTTON_HPP

#include <functional>

#include "engine/display/sprite.hpp"
#include "engine/gui/rect_component.hpp"
#include "pingus/translatable_string.hpp"

namespace pingus::editor {

class IconButton : public gui::RectComponent
{
public:
  enum class Style { Toolbar, Tab };

  IconButton(Style style, Vector2i const& pos, std::string const& image,
             TranslatableString const& tooltip, std::function<void()> on_click,
             std::function<bool()> is_active = {});

  void draw(DrawingContext& gc) override;
  void update(float delta) override;
  void cancel_drag() override { mouse_down = false; }
  void on_primary_button_press(int, int) override { mouse_down = true; }
  void on_primary_button_release(int, int) override { mouse_down = false; }
  void on_primary_button_click(int, int) override { on_click(); }

private:
  Sprite raised;
  Sprite pressed;
  Sprite icon;
  TranslatableString tooltip;
  std::function<void()> on_click;
  std::function<bool()> is_active;
  bool mouse_down = false;
};

} // namespace pingus::editor

#endif
