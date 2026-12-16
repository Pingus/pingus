// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <filesystem>
#include <random>

#include "editor/editor_level.hpp"
#include "editor/editor_recovery.hpp"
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

TEST_F(EditorLevelTest, recovery_is_a_separate_loadable_level)
{
  EditorLevel level;
  EditorRecovery recovery(dir.string(), level);
  recovery.update(20, level);
  EXPECT_TRUE(fs::is_empty(dir));
  level.set_levelname("Unsaved work");
  recovery.update(14, level);
  EXPECT_TRUE(fs::is_empty(dir));
  recovery.update(1, level);
  ASSERT_FALSE(fs::is_empty(dir));
  auto const path = fs::directory_iterator(dir)->path();
  ASSERT_TRUE(recovery.is_copy(path.string()));
  auto restored = EditorLevel::from_level_file(Pathname(path.string(), Pathname::SYSTEM_PATH));
  EXPECT_EQ("Unsaved work", restored->get_levelname());

  level.set_author("second edit");
  recovery.checkpoint(level);
  EXPECT_EQ(level.serialize(), System::read_file(path.string()));
  EXPECT_EQ(1, std::distance(fs::directory_iterator(dir), fs::directory_iterator()));

  auto const destination = (dir / "saved.pingus").string();
  level.save_level(destination);
  recovery.saved(level, destination);
  recovery.checkpoint(level);
  EXPECT_FALSE(fs::exists(path));
  EXPECT_EQ(level.serialize(), System::read_file(destination));
}

TEST_F(EditorLevelTest, recovery_keeps_interrupted_documents_separate)
{
  EditorLevel level;
  {
    EditorRecovery first(dir.string(), level);
    level.set_author("first");
    first.checkpoint(level);
  }
  EditorRecovery second(dir.string(), level);
  level.set_author("second");
  second.checkpoint(level);
  EXPECT_EQ(2, std::distance(fs::directory_iterator(dir), fs::directory_iterator()));
  level.set_author("first");
  second.checkpoint(level);
  ASSERT_EQ(1, std::distance(fs::directory_iterator(dir), fs::directory_iterator()));
  EXPECT_EQ(level.serialize(), System::read_file(fs::directory_iterator(dir)->path().string()));
}

TEST_F(EditorLevelTest, failed_recovery_is_retried)
{
  EditorLevel level;
  auto const folder = dir / "unavailable";
  EditorRecovery recovery(folder.string(), level);
  level.set_levelname("Retry");
  EXPECT_THROW(recovery.checkpoint(level), std::system_error);
  fs::create_directory(folder);
  recovery.checkpoint(level);
  ASSERT_FALSE(fs::is_empty(folder));
  auto const copy = fs::directory_iterator(folder)->path().string();
  recovery.saved(level, copy);
  EXPECT_TRUE(fs::exists(copy));
}

} // namespace
} // namespace pingus::editor
