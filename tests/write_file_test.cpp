// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <filesystem>
#include <random>
#include <system_error>

#ifdef __linux__
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#endif

#include "util/system.hpp"

namespace pingus {
namespace {

namespace fs = std::filesystem;

class WriteFileTest : public testing::Test
{
protected:
  fs::path dir;

  void SetUp() override
  {
    auto const path = fs::temp_directory_path() / ("pingus-write-" + std::to_string(std::random_device{}()));
    ASSERT_TRUE(fs::create_directory(path));
    dir = path;
  }

  void TearDown() override
  {
    if (!dir.empty())
      fs::remove_all(dir);
  }

  void expect_only(fs::path const& path)
  {
    auto it = fs::directory_iterator(dir);
    ASSERT_NE(it, fs::directory_iterator());
    EXPECT_EQ(path, it->path());
    EXPECT_EQ(++it, fs::directory_iterator());
  }
};

TEST_F(WriteFileTest, replaces_complete_file)
{
  auto const path = (dir / "level.pingus").string();
  std::string content(1024 * 1024 + 17, 'x');
  content[1] = '\0';
  content[2] = '\n';
  System::write_file(path, "old");
  System::write_file(path, content);
  EXPECT_EQ(content, System::read_file(path));
  System::write_file(path, "");
  EXPECT_EQ(0u, fs::file_size(path));
  expect_only(path);
}

TEST_F(WriteFileTest, failed_replacement_removes_temporary_file)
{
  auto const path = dir / "directory";
  fs::create_directory(path);
  EXPECT_THROW(System::write_file(path.string(), "new"), std::system_error);
  EXPECT_TRUE(fs::is_directory(path));
  expect_only(path);
}

#if defined(__linux__) && GTEST_HAS_DEATH_TEST
TEST_F(WriteFileTest, short_write_preserves_previous_file)
{
  auto const path = (dir / "level.pingus").string();
  System::write_file(path, "original");
  // Limit only the child. The first write is short, the next fails with EFBIG.
  struct rlimit limit{4, 4};
  EXPECT_EXIT({
    std::signal(SIGXFSZ, SIG_IGN);
    if (setrlimit(RLIMIT_FSIZE, &limit) != 0)
      _exit(2);
    try
    {
      System::write_file(path, "incomplete");
      _exit(3);
    }
    catch (std::system_error const& err)
    {
      _exit(err.code() == std::errc::file_too_large ? 0 : 4);
    }
  }, testing::ExitedWithCode(0), "");
  EXPECT_EQ("original", System::read_file(path));
  expect_only(path);
}
#endif

} // namespace
} // namespace pingus
