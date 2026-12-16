// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "editor/inputbox.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/screen/gui_screen.hpp"
#include "pingus/event_name.hpp"

namespace pingus {
namespace {

class FocusScreen : public GUIScreen
{
public:
  FocusScreen()
  {
    resize({640, 480});
    panel = gui_manager->create<gui::GroupComponent>(Rect(10, 10, 400, 300));
    field = panel->create<editor::Inputbox>(Rect(10, 10, 200, 50));
  }

  void on_action_down_press() override { ++actions; }
  void on_escape_press() override { ++escapes; }

  void click(int x, int y)
  {
    update_input(input::makePointerEvent(STANDARD_POINTER, static_cast<float>(x), static_cast<float>(y)));
    update_input(input::makeButtonEvent(PRIMARY_BUTTON, input::BUTTON_PRESSED));
    update_input(input::makeButtonEvent(PRIMARY_BUTTON, input::BUTTON_RELEASED));
  }

  gui::GroupComponent* panel;
  editor::Inputbox* field;
  int actions = 0;
  int escapes = 0;
};

TEST(GUIFocusTest, text_goes_only_to_the_visible_focused_field)
{
  FocusScreen screen;
  SDL_TextInputEvent event{};
  event.text = "aé🐧";
  auto const text = input::makeTextInputEvent(event);
  screen.update_input(input::makePointerEvent(STANDARD_POINTER, 50, 40));
  screen.update_input(text);
  EXPECT_TRUE(screen.field->get_text().empty());
  screen.click(50, 40);
  EXPECT_TRUE(screen.wants_text_input());
  screen.update_input(text);
  SDL_KeyboardEvent backspace{};
  backspace.key = SDLK_BACKSPACE;
  backspace.down = true;
  screen.update_input(input::makeKeyboardEvent(backspace));
  EXPECT_EQ(screen.field->get_text(), "aé");
  screen.update_input(input::makeKeyboardEvent(backspace));
  EXPECT_EQ(screen.field->get_text(), "a");
  screen.panel->hide();
  EXPECT_FALSE(screen.wants_text_input());
  screen.update_input(text);
  EXPECT_EQ(screen.field->get_text(), "a");
  screen.panel->show();
  EXPECT_FALSE(screen.wants_text_input());
}

TEST(GUIFocusTest, editing_suppresses_mapped_controls_until_focus_leaves)
{
  FocusScreen screen;
  auto const action = input::makeButtonEvent(ACTION_DOWN_BUTTON, input::BUTTON_PRESSED);
  screen.click(50, 40);
  screen.update_input(action);
  EXPECT_EQ(screen.actions, 0);
  screen.update_input(input::makeButtonEvent(ESCAPE_BUTTON, input::BUTTON_PRESSED));
  EXPECT_EQ(screen.escapes, 1);
  screen.click(500, 300);
  EXPECT_FALSE(screen.wants_text_input());
  EXPECT_FALSE(screen.field->has_focus());
  screen.update_input(action);
  EXPECT_EQ(screen.actions, 1);
}

} // namespace
} // namespace pingus
