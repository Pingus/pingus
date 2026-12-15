// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "engine/gui/list_scroll.hpp"
#include "engine/input/controller.hpp"
#include "engine/input/controller_description.hpp"

using namespace pingus;

TEST(ListScrollTest, short_lists_fit_without_scrolling)
{
  gui::ListScroll list(4, 240);
  for (int count : {0, 3, 4})
  {
    list.reset(count);
    list.wheel(-1);
    list.scroll(1);
    list.press(120);
    EXPECT_FALSE(list.scrollable());
    EXPECT_FALSE(list.dragging());
    EXPECT_EQ(list.first(), 0);
    EXPECT_EQ(list.end(), count);
    EXPECT_EQ(list.thumb_top(), 0);
    EXPECT_EQ(list.thumb_height(), 240);
  }
}

TEST(ListScrollTest, thumb_tracks_visible_fraction_and_page_clicks)
{
  gui::ListScroll list(4, 240);
  list.reset(12);
  EXPECT_EQ(list.thumb_height(), 80);
  list.press(80);
  EXPECT_EQ(list.first(), 4);
  EXPECT_EQ(list.thumb_top(), 80);
  list.press(239);
  list.scroll(1);
  EXPECT_EQ(list.first(), 8);
  EXPECT_EQ(list.end(), 12);
  EXPECT_EQ(list.thumb_top() + list.thumb_height(), 240);
  list.press(159);
  EXPECT_EQ(list.first(), 4);
}

TEST(ListScrollTest, drag_keeps_grab_offset_and_clamps_at_both_ends)
{
  gui::ListScroll list(10, 200);
  list.reset(20);
  list.press(75);
  list.drag(125);
  EXPECT_EQ(list.first(), 5);
  list.drag(-10);
  EXPECT_EQ(list.first(), 0);
  list.drag(300);
  EXPECT_EQ(list.first(), 10);
  list.release();
  list.drag(0);
  EXPECT_EQ(list.first(), 10);
  list.reset(500);
  EXPECT_EQ(list.first(), 0);
  EXPECT_GE(list.thumb_height(), 16);
  list.press(5);
  list.drag(205);
  EXPECT_EQ(list.end(), 500);
}

TEST(ListScrollTest, wheel_preserves_fractional_and_repeated_ticks)
{
  input::Controller controller(input::ControllerDescription{});
  SDL_MouseWheelEvent wheel{};
  wheel.y = 0.5f;
  wheel.direction = SDL_MOUSEWHEEL_FLIPPED;
  controller.add_mouse_wheel_event(wheel);
  controller.add_mouse_wheel_event(wheel);
  wheel.direction = SDL_MOUSEWHEEL_NORMAL;
  wheel.y = -2.0f;
  controller.add_mouse_wheel_event(wheel);

  input::EventLst events;
  controller.poll_events(events);
  ASSERT_EQ(events.size(), 3u);
  gui::ListScroll list(4, 240);
  list.reset(8);
  for (auto const& event : events)
  {
    ASSERT_EQ(event.type, input::MOUSE_WHEEL_EVENT_TYPE);
    list.wheel(event.wheel.y);
  }
  EXPECT_EQ(list.first(), 3);
  list.wheel(-4.5f);
  EXPECT_EQ(list.first(), 4);
  list.wheel(1);
  EXPECT_EQ(list.first(), 3);
  list.wheel(5.5f);
  EXPECT_EQ(list.first(), 0);
  list.wheel(-1);
  EXPECT_EQ(list.first(), 1);
}
