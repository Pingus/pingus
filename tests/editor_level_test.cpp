// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <filesystem>
#include <random>

#include "editor/editor_level.hpp"
#include "pingus/path_manager.hpp"
#include "util/pathname.hpp"
#include "util/system.hpp"

namespace pingus::editor {
namespace {

namespace fs = std::filesystem;

class EditorLevelTest : public testing::Test
{
protected:
  std::string original_path = g_path_manager.get_path();
  fs::path dir;

  void SetUp() override
  {
    auto const path = fs::temp_directory_path() / ("pingus-editor-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(fs::create_directory(path));
    dir = path;
    g_path_manager.set_path(dir.string());
  }

  void TearDown() override
  {
    g_path_manager.set_path(original_path);
    if (!dir.empty())
      fs::remove_all(dir);
  }

  std::unique_ptr<EditorLevel> load(std::string const& objects)
  {
    System::write_file((dir / "test.pingus").string(),
                       "(pingus-level (version 3) (head (levelsize 640 480) (actions)) (objects " + objects + "))");
    return EditorLevel::from_level_file(Pathname("test.pingus"));
  }
};

TEST_F(EditorLevelTest, missing_nested_prefab_rejects_entire_level)
{
  System::write_file((dir / "outer.prefab").string(),
                     R"((pingus-prefab (objects (group (objects (prefab (name "absent")))))))");
  try
  {
    load(R"((group (objects)) (prefab (name "outer")))");
    FAIL() << "Missing reference silently dropped";
  }
  catch (std::runtime_error const& err)
  {
    EXPECT_NE(std::string::npos, std::string(err.what()).find("absent.prefab"));
  }
}

TEST_F(EditorLevelTest, rejects_unnamed_and_cyclic_prefabs)
{
  EXPECT_THROW(load("(prefab)"), std::runtime_error);
  System::write_file((dir / "a.prefab").string(), R"((pingus-prefab (objects (prefab (name "b")))))");
  System::write_file((dir / "b.prefab").string(), R"((pingus-prefab (objects (prefab (name "a")))))");
  EXPECT_THROW(load(R"((prefab (name "a")))"), std::runtime_error);
}

TEST_F(EditorLevelTest, sibling_prefabs_are_independent)
{
  System::write_file((dir / "a.prefab").string(), "(pingus-prefab (objects))");
  auto level = load(R"((prefab (name "a") (position 1 2 3)) (prefab (name "a") (position 4 5 6)))");
  ASSERT_EQ(2u, level->get_objects()->size());
  EXPECT_EQ(1.0f, level->get_objects()->front()->get_pos().x());
  EXPECT_EQ(4.0f, level->get_objects()->back()->get_pos().x());
}

} // namespace
} // namespace pingus::editor
