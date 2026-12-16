// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "pingus/animation_clock.hpp"
#include "util/snapshot.hpp"

using namespace pingus;

TEST(SnapshotTest, round_trip_preserves_fractional_animation_ticks)
{
  AnimationClock clock(100, 4, false);
  for (int i = 0; i < 6; ++i) clock.update();
  Snapshot writer;
  writer(clock);
  auto const data = std::move(writer).finish();

  AnimationClock restored(100, 4, false);
  Snapshot reader(data);
  reader(restored);
  std::move(reader).finish();
  for (int i = 0; i < 10; ++i)
  {
    clock.update();
    restored.update();
    EXPECT_EQ(clock.frame(), restored.frame());
    EXPECT_EQ(clock.is_finished(), restored.is_finished());
  }
  EXPECT_TRUE(restored.is_finished());

  AnimationClock changed(90, 4, false);
  EXPECT_THROW(Snapshot{data}(changed), std::runtime_error);
}

TEST(SnapshotTest, byte_order_and_validation)
{
  int number = -3;
  float fraction = -0.5f;
  bool flag = true;
  std::string text = "abc";
  Snapshot writer;
  writer(number, fraction, flag);
  writer.string(text, 3);
  auto const data = std::move(writer).finish();
  EXPECT_EQ(data, std::string("\xfd\xff\xff\xff\x00\x00\x00\xbf\x01\x03\x00\x00\x00" "abc", 16));

  Snapshot reader(data);
  number = 0;
  fraction = 0;
  flag = false;
  reader(number, fraction, flag);
  EXPECT_EQ(number, -3);
  EXPECT_EQ(fraction, -0.5f);
  EXPECT_TRUE(flag);
  std::string result;
  EXPECT_THROW(reader.string(result, 2), std::runtime_error);
  EXPECT_THROW(std::move(reader).finish(), std::runtime_error);
  EXPECT_THROW(Snapshot{"x"}(flag), std::runtime_error);
  EXPECT_THROW(Snapshot{"x"}(number), std::runtime_error);
}
