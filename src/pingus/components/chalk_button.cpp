// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/components/chalk_button.hpp"

#include "engine/display/drawing_context.hpp"
#include "pingus/fonts.hpp"
#include "pingus/sound_event.hpp"

namespace pingus {

void
ChalkButton::set(std::string text, Callback callback, bool selected)
{
  m_text = std::move(text);
  m_callback = std::move(callback);
  m_selected = selected;
}

void
ChalkButton::draw(DrawingContext& gc)
{
  bool const active = m_callback != nullptr;
  if (m_selected || (active && m_hover))
    gc.draw_fillrect(rect, Color(255, 255, 255, m_selected ? 60 : 30));
  gc.draw_rect(rect, active && m_hover ? Color(255, 255, 0) :
               Color(255, 255, 255, active || m_selected ? 200 : 60));

  Size const bounds(rect.width() - 12, fonts::chalk_normal.get_height());
  gc.print_fitted(fonts::chalk_normal, geom::origin::TOP_CENTER,
                  {rect.left() + rect.width() / 2, rect.top() + (rect.height() - bounds.height()) / 2},
                  bounds, m_text);
}

void
ChalkButton::on_pointer_enter()
{
  m_hover = true;
  if (m_callback)
    sound_event("menu-hover").play();
}

void
ChalkButton::on_primary_button_release(int x, int y)
{
  bool const clicked = m_pressed && is_at(x, y);
  m_pressed = false;
  // The callback usually gives this button a new one.
  if (auto const callback = m_callback; clicked && callback)
    callback();
}

} // namespace pingus
