// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "engine/sound/sound_dummy.hpp"
#include "pingus/path_manager.hpp"
#include "pingus/screens/playback.hpp"
#include "pingus/game_time.hpp"

namespace pingus {
namespace {

class RecordingSound final : public sound::PingusSoundDummy
{
public:
  struct Loop final : sound::SoundLoop
  {
    explicit Loop(int& count_) : count(count_) { ++count; }
    ~Loop() override { --count; }
    int& count;
  };

  void real_play_sound(std::string const&, float, float) override { ++clicks; }

  std::unique_ptr<sound::SoundLoop> real_play_loop(std::string const&, float) override
  {
    ++starts;
    return std::make_unique<Loop>(active);
  }

  int clicks = 0;
  int starts = 0;
  int active = 0;
};

TEST(PlaybackTest, wall_clock_speed_does_not_change_level_time)
{
  Playback playback;
  EXPECT_EQ(playback.advance(0.010f, 20), 0);
  EXPECT_EQ(playback.advance(0.010f, 20), 1);
  EXPECT_EQ(playback.advance(0.010f, 0), 10);
  EXPECT_EQ(playback.advance(0.010f, -1), 10);
  EXPECT_EQ(playback.advance(1.0f, 1000), 1);
  EXPECT_EQ(GameTime::seconds_to_ticks(5), 250);
  EXPECT_EQ(GameTime::ticks_to_seconds(250), 5);
  EXPECT_EQ(GameTime::seconds_to_ticks(-1), -1);
}

TEST(PlaybackTest, winding_tracks_mode_changes_and_session_lifetime)
{
  g_path_manager.set_path("data/");
  auto backend = std::make_unique<RecordingSound>();
  auto& log = *backend;
  sound::PingusSound::init(std::move(backend));
  {
    Playback playback;
    playback.set_mode(Playback::Normal);
    EXPECT_EQ(log.clicks, 0);

    playback.set_mode(Playback::FastForward);
    playback.set_mode(Playback::FastForward);
    EXPECT_EQ(playback.advance(0.02f, 20), 4);
    EXPECT_EQ(log.starts, 1);
    EXPECT_EQ(log.active, 1);
    EXPECT_EQ(log.clicks, 1);

    playback.set_mode(Playback::Paused);
    EXPECT_EQ(playback.advance(1.0f, 20), 0);
    EXPECT_EQ(log.active, 0);
    playback.set_mode(Playback::FastForward);
    playback.set_mode(Playback::Normal);
    EXPECT_EQ(log.active, 0);
    playback.set_mode(Playback::FastForward);
    EXPECT_EQ(log.active, 1);
  }
  EXPECT_EQ(log.active, 0);
  sound::PingusSound::deinit();
}

} // namespace
} // namespace pingus
