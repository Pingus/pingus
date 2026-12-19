// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "engine/input/pinch.hpp"

using pingus::input::PinchRecognizer;

TEST(PinchRecognizer, spread_zooms_and_travel_pans_back_to_the_same_span)
{
  PinchRecognizer pinch;
  EXPECT_FALSE(pinch.finger(1, 1, 0, 0, true));

  auto const begin = pinch.finger(1, 2, 100, 0, true);
  ASSERT_TRUE(begin);
  EXPECT_TRUE(begin->active);
  EXPECT_FLOAT_EQ(begin->scale, 1);
  EXPECT_FLOAT_EQ(begin->x, 50);
  EXPECT_FLOAT_EQ(begin->y, 0);
  EXPECT_FLOAT_EQ(begin->dx, 0);

  auto const moved_a = pinch.finger(1, 1, 30, 10, true);
  ASSERT_TRUE(moved_a);
  auto const moved_b = pinch.finger(1, 2, 130, 10, true);
  ASSERT_TRUE(moved_b);

  EXPECT_NEAR(moved_a->scale * moved_b->scale, 1, 1e-4);
  EXPECT_NEAR(moved_a->dx + moved_b->dx, 30, 1e-3);
  EXPECT_NEAR(moved_a->dy + moved_b->dy, 10, 1e-3);
  EXPECT_FLOAT_EQ(moved_b->x, 80);
  EXPECT_FLOAT_EQ(moved_b->y, 10);
}

TEST(PinchRecognizer, close_fingers_wait_until_the_span_can_be_measured)
{
  PinchRecognizer pinch;
  pinch.finger(1, 1, 0, 0, true);
  auto const begin = pinch.finger(1, 2, 10, 0, true);
  ASSERT_TRUE(begin);
  auto const wider = pinch.finger(1, 2, 20, 0, true);
  ASSERT_TRUE(wider);
  EXPECT_FLOAT_EQ(wider->scale, 1);
  auto const spread = pinch.finger(1, 2, 40, 0, true);
  ASSERT_TRUE(spread);
  EXPECT_FLOAT_EQ(spread->scale, 2);
}

TEST(PinchRecognizer, lifting_one_finger_ends_the_gesture_until_a_new_pair)
{
  PinchRecognizer pinch;
  pinch.finger(1, 1, 0, 0, true);
  pinch.finger(1, 2, 80, 0, true);
  pinch.finger(1, 3, 40, 40, true);
  auto const ignored = pinch.finger(1, 3, 40, 80, true);
  ASSERT_TRUE(ignored);
  EXPECT_FLOAT_EQ(ignored->scale, 1);
  EXPECT_FLOAT_EQ(ignored->dx, 0);

  auto const ended = pinch.finger(1, 2, 80, 0, false);
  ASSERT_TRUE(ended);
  EXPECT_FALSE(ended->active);
  // The other two contacts stay down, so they must not start a new pinch.
  EXPECT_FALSE(pinch.finger(1, 1, 10, 0, true));
  EXPECT_FALSE(pinch.finger(1, 3, 40, 80, false));

  auto const again = pinch.finger(1, 2, 90, 0, true);
  ASSERT_TRUE(again);
  EXPECT_TRUE(again->active);
  EXPECT_FLOAT_EQ(again->scale, 1);
}

TEST(PinchRecognizer, cumulative_platform_scale_becomes_a_per_update_factor)
{
  PinchRecognizer pinch;
  pinch.set_cumulative_platform_scale(true);
  auto const begin = pinch.platform_begin(12, 24);
  ASSERT_TRUE(begin);
  EXPECT_FLOAT_EQ(begin->scale, 1);
  EXPECT_FLOAT_EQ(begin->x, 12);

  auto const first = pinch.platform_update(1.2f, 12, 24);
  auto const second = pinch.platform_update(1.5f, 14, 24);
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  EXPECT_FLOAT_EQ(first->scale, 1.2f);
  EXPECT_FLOAT_EQ(second->scale, 1.5f / 1.2f);
  EXPECT_FLOAT_EQ(second->x, 14);

  auto const ended = pinch.platform_end(14, 24);
  ASSERT_TRUE(ended);
  EXPECT_FALSE(ended->active);
  EXPECT_FALSE(pinch.platform_end(14, 24));
}

TEST(PinchRecognizer, incremental_platform_scale_is_used_as_reported)
{
  PinchRecognizer pinch;
  pinch.set_cumulative_platform_scale(false);
  ASSERT_TRUE(pinch.platform_begin(0, 0));
  auto const first = pinch.platform_update(1.2f, 0, 0);
  auto const second = pinch.platform_update(1.1f, 0, 0);
  ASSERT_TRUE(first);
  ASSERT_TRUE(second);
  EXPECT_FLOAT_EQ(first->scale, 1.2f);
  EXPECT_FLOAT_EQ(second->scale, 1.1f);
}

TEST(PinchRecognizer, finger_pair_suppresses_the_platform_gesture)
{
  PinchRecognizer pinch;
  pinch.set_cumulative_platform_scale(false);
  pinch.finger(1, 1, 0, 0, true);
  pinch.finger(1, 2, 100, 0, true);
  EXPECT_FALSE(pinch.platform_begin(50, 0));
  EXPECT_FALSE(pinch.platform_update(2, 50, 0));
  EXPECT_FALSE(pinch.platform_end(50, 0));
}
