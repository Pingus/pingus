// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_COMPONENTS_CHALK_BUTTON_HPP
#define HEADER_PINGUS_PINGUS_COMPONENTS_CHALK_BUTTON_HPP

#include <functional>
#include <string>

#include "engine/gui/rect_component.hpp"

namespace pingus {

/** Outlined text button for the blackboard menus. */
class ChalkButton : public gui::RectComponent
{
public:
  using Callback = std::function<void ()>;

  ChalkButton() = default;

  /** An empty callback disables the button. The text is shown as it is. */
  void set(std::string text, Callback callback, bool selected = false);

  void draw(DrawingContext& gc) override;
  void cancel_drag() override { m_pressed = false; }
  void on_pointer_enter() override;
  void on_pointer_leave() override { m_hover = false; }
  void on_primary_button_press(int x, int y) override { m_pressed = true; }
  void on_primary_button_release(int x, int y) override;

private:
  std::string m_text;
  Callback m_callback;
  bool m_selected = false;
  bool m_hover = false;
  bool m_pressed = false;
};

} // namespace pingus

#endif
