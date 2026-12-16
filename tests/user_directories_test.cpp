// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "util/system.hpp"

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(__EMSCRIPTEN__) && !defined(ANDROID) && !defined(PINGUS_NO_XDGCPP)
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>

namespace pingus {
namespace {

namespace fs = std::filesystem;

class UserDirectoriesTest : public testing::Test
{
protected:
  fs::path home;
  std::map<std::string, std::optional<std::string>> saved;

  void SetUp() override
  {
    auto pattern = (fs::temp_directory_path() / "pingus-profile-XXXXXX").string();
    ASSERT_NE(nullptr, mkdtemp(pattern.data()));
    home = pattern;
    for (auto const* name : {"HOME", "XDG_CONFIG_HOME", "XDG_DATA_HOME", "XDG_STATE_HOME", "XDG_CACHE_HOME"})
    {
      auto& value = saved[name];
      if (auto const* old = std::getenv(name))
        value = old;
      ASSERT_EQ(0, unsetenv(name));
    }
    ASSERT_EQ(0, setenv("HOME", home.c_str(), 1));
  }

  void TearDown() override
  {
    for (auto const& [name, value] : saved)
    {
      if (value)
        setenv(name.c_str(), value->c_str(), 1);
      else
        unsetenv(name.c_str());
    }
    if (!home.empty())
      fs::remove_all(home);
  }
};

TEST_F(UserDirectoriesTest, defaults)
{
  auto const dirs = UserDirectories::create();
  EXPECT_EQ(home / ".config/pingus-0.8/", dirs.config);
  EXPECT_EQ(home / ".local/share/pingus-0.8/", dirs.data);
  EXPECT_EQ(home / ".local/state/pingus-0.8/", dirs.state);
  EXPECT_EQ(home / ".cache/pingus-0.8/", dirs.cache);
  EXPECT_TRUE(fs::is_directory(dirs.cache));
  EXPECT_TRUE(fs::is_empty(dirs.config));
}

TEST_F(UserDirectoriesTest, imports_missing_directories_only)
{
  ASSERT_EQ(0, setenv("XDG_CONFIG_HOME", (home / "cfg").c_str(), 1));
  ASSERT_EQ(0, setenv("XDG_DATA_HOME", (home / "data").c_str(), 1));
  ASSERT_EQ(0, setenv("XDG_STATE_HOME", (home / "state").c_str(), 1));
  ASSERT_EQ(0, setenv("XDG_CACHE_HOME", (home / "cache").c_str(), 1));
  auto const old = UserDirectories::create((home / "cfg/pingus-0.8").string());
  std::ofstream(old.data + "levels/dist/test.pingus") << "level";
  std::ofstream(old.data + "savegames/savegames.scm") << "progress";
  std::ofstream(old.state + "backup/test") << "state";
  std::ofstream(old.cache + "thumbnail") << "old";

  auto const dirs = UserDirectories::create();
  EXPECT_EQ(old.config, dirs.config);
  EXPECT_EQ(home / "data/pingus-0.8/", dirs.data);
  EXPECT_EQ(home / "state/pingus-0.8/", dirs.state);
  EXPECT_EQ(home / "cache/pingus-0.8/", dirs.cache);
  EXPECT_TRUE(fs::is_empty(dirs.cache));
  EXPECT_EQ("level", System::read_file(dirs.data + "levels/dist/test.pingus"));
  EXPECT_EQ("state", System::read_file(dirs.state + "backup/test"));
  EXPECT_EQ("progress", System::read_file(dirs.data + "savegames/savegames.scm"));

  std::ofstream(dirs.data + "savegames/savegames.scm") << "new";
  UserDirectories::create();
  EXPECT_EQ("new", System::read_file(dirs.data + "savegames/savegames.scm"));
  EXPECT_EQ("progress", System::read_file(old.data + "savegames/savegames.scm"));
}

TEST_F(UserDirectoriesTest, portable_override)
{
  auto const path = (home / "portable/").string();
  auto const dirs = UserDirectories::create(path);
  EXPECT_EQ(path, dirs.config);
  EXPECT_EQ(path, dirs.data);
  EXPECT_EQ(path, dirs.state);
  EXPECT_EQ(path + "cache/", dirs.cache);
  EXPECT_TRUE(fs::is_directory(path + "savegames"));
  EXPECT_TRUE(fs::is_directory(path + "backup"));
  EXPECT_FALSE(fs::exists(home / ".config"));
}

} // namespace
} // namespace pingus
#endif
