// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PINGUS_NO_SOUND

#include <array>
#include <memory>
#include <sstream>

#include <gtest/gtest.h>
#include <wstsound/sound_error.hpp>
#include <wstsound/sound_file.hpp>

TEST(Music, bundled_modules)
{
  for (auto const* path : {"data/music/pingus-6.it", "data/music/gd-giirm.s3m"})
  {
    SCOPED_TRACE(path);
    auto file = wstsound::SoundFile::from_file(path);
    std::array<char, 4096> samples;
    EXPECT_GT(file->read(samples.data(), samples.size()), 0u);
  }
}

TEST(Music, reject_truncated_module)
{
  std::string const truncated = "IMPM" + std::string(60, '\0');
  EXPECT_THROW(wstsound::SoundFile::from_stream(std::make_unique<std::istringstream>(truncated)),
               wstsound::SoundError);
}

#endif
