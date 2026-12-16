// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <sstream>

#include "pingus/savegame.hpp"
#include "util/writer.hpp"

using namespace pingus;

TEST(SavegameTest, independent_records_survive_replays)
{
  Savegame record("tutorial", Savegame::ACCESSIBLE, 0, 0);
  record.merge({"tutorial", Savegame::ACCESSIBLE, 2, 3});
  record.merge({"tutorial", Savegame::ACCESSIBLE, 1, 2});
  EXPECT_EQ(record.get_status(), Savegame::ACCESSIBLE);
  EXPECT_EQ(record.get_saved_pingus(), 3);

  record.merge({"tutorial", Savegame::FINISHED, 1200, 7});
  record.merge({"tutorial", Savegame::FINISHED, 1500, 9});
  record.merge({"tutorial", Savegame::FINISHED, 1100, 6});
  record.merge({"tutorial", Savegame::FINISHED, 1300, 8});
  record.merge({"tutorial", Savegame::ACCESSIBLE, 300, 0});
  record.merge({"tutorial", Savegame::NONE, 0, 0});
  EXPECT_EQ(record.get_status(), Savegame::FINISHED);
  EXPECT_EQ(record.get_needed_time(), 1100);
  EXPECT_EQ(record.get_saved_pingus(), 9);
}

TEST(SavegameTest, old_progress_round_trips_with_improved_rescue_count)
{
  auto const original = ReaderDocument::from_string(
    R"((level (filename "tutorial") (status "finished") (time 900) (saved-pingus 5)))");
  Savegame record(original.get_mapping());
  record.merge({"tutorial", Savegame::FINISHED, 1200, 8});

  std::ostringstream out;
  {
    Writer writer(out);
    record.write_sexpr(writer);
  }

  auto const doc = ReaderDocument::from_string(out.str());
  Savegame const loaded(doc.get_mapping());
  EXPECT_EQ(loaded.get_status(), Savegame::FINISHED);
  EXPECT_EQ(loaded.get_filename(), "tutorial");
  EXPECT_EQ(loaded.get_needed_time(), 900);
  EXPECT_EQ(loaded.get_saved_pingus(), 8);
}
