// SPDX-FileCopyrightText: 2007–2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "editor/icon_button.hpp"

#include <algorithm>
#include <utility>

#include "engine/display/drawing_context.hpp"
#include "pingus/fonts.hpp"

namespace pingus::editor {

IconButton::IconButton(Style style, Vector2i const& pos, std::string const& image,
                       TranslatableString const& tooltip_, std::function<void()> on_click_,
                       std::function<bool()> is_active_) :
  raised(style == Style::Toolbar ? "core/editor/button-raised" : "core/editor/obj_button-raised"),
  pressed(style == Style::Toolbar ? "core/editor/button-pressed" : "core/editor/obj_button-pressed"),
  icon(image),
  tooltip(tooltip_),
  on_click(std::move(on_click_)),
  is_active(std::move(is_active_))
{
  set_rect(Rect(pos, Size(raised.get_width(), raised.get_height())));
}

void
IconButton::draw(DrawingContext& gc)
{
  Vector2i const pos(rect.left(), rect.top());
  if (mouse_down || (is_active && is_active()))
    gc.draw(pressed, pos);
  else if (has_mouse_over())
    gc.draw(raised, pos);

  gc.draw(icon, pos + geom::ioffset((rect.width() - icon.get_width()) / 2,
                                   (rect.height() - icon.get_height()) / 2));

  if (has_mouse_over())
  {
    auto const& font = fonts::editor;
    auto const text = tooltip.translate();
    int const width = static_cast<int>(font.get_width(text)) + 8;
    int const center = rect.left() + rect.width() / 2;
    int const left = std::clamp(center - width / 2, 0, std::max(0, gc.get_width() - width));
    int const top = rect.bottom() + 2;
    Rect const box(left, top, left + width, top + font.get_height() + 6);
    gc.draw_fillrect(box, Color(255, 255, 200), 1000.0f);
    gc.draw_rect(box, Color(0, 0, 0), 1000.0f);
    gc.print_left(font, Vector2i(left + 3, top + 1), text, 1000.0f);
  }
}

void
IconButton::update(float delta)
{
  icon.update(delta);
}

} // namespace pingus::editor
