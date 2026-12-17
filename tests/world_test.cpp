// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

// Integration tests running small levels through the World simulation.
// Needs the game data, ctest runs it from the source directory.

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "engine/display/display.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/input/driver_factory.hpp"
#include "engine/input/manager.hpp"
#include "engine/screen/screen_manager.hpp"
#include "engine/sound/sound.hpp"
#include "engine/sound/sound_dummy.hpp"
#include "pingus/collision_map.hpp"
#include "pingus/collision_mask.hpp"
#include "pingus/components/button_panel.hpp"
#include "pingus/components/playfield.hpp"
#include "pingus/ecs/components.hpp"
#include "pingus/event_name.hpp"
#include "pingus/globals.hpp"
#include "pingus/ground_map.hpp"
#include "pingus/particles/pingu_particle_holder.hpp"
#include "pingus/path_manager.hpp"
#include "pingus/pingu.hpp"
#include "pingus/pingu_holder.hpp"
#include "pingus/pingus_demo.hpp"
#include "pingus/pingus_level.hpp"
#include "pingus/resource.hpp"
#include "pingus/resume_state.hpp"
#include "util/system.hpp"
#include "pingus/screens/playback.hpp"
#include "pingus/server.hpp"
#include "pingus/sound_event.hpp"
#include "pingus/state_hash.hpp"
#include "pingus/world.hpp"
#include "util/pathname.hpp"

using namespace pingus;

namespace {

struct Recorder final : sound::PingusSoundDummy
{
  std::vector<std::string> sounds;
  void real_play_sound(std::string const& name, float, float) override { sounds.push_back(name); }
};

class WorldTest : public ::testing::Test
{
protected:
  static void SetUpTestSuite()
  {
    static bool initialized = false;
    if (!initialized)
    {
      g_path_manager.set_path("data/");
      Resource::init();
      Display::create_window(FramebufferType::NULL_FRAMEBUFFER, geom::isize(640, 480), false, false);
      initialized = true;
    }
    sound::PingusSound::init(std::make_unique<sound::PingusSoundDummy>());
  }

  static void TearDownTestSuite()
  {
    sound::PingusSound::deinit();
  }

  /** Create a World for a level with the given objects. The level is 640x300
      with a solid floor at y=150 and an entrance at (100, 140) releasing
      'pingus' pingus to the right. */
  static std::unique_ptr<World> make_world(std::string const& objects, int pingus = 2)
  {
    std::string floor;
    for (int x = 0; x < 640; x += 64) {
      floor += "(groundpiece (type \"solid\") (position " + std::to_string(x) + " 150 0)"
        " (surface (image \"groundpieces/solid/misc/metalplate_horiz\") (modifier \"ROT0\")))\n";
    }

    std::string const level =
      "(pingus-level (version 3)\n"
      " (head (levelname \"test\") (description \"\") (author \"\")"
      "  (number-of-pingus " + std::to_string(pingus) + ") (number-to-save 0) (time -1)"
      "  (music \"none\") (actions) (levelsize 640 300))\n"
      " (objects\n"
      "  (solidcolor-background (colori 0 0 0 255))\n"
      "  (entrance (position 100 140 0) (direction \"right\") (release-rate 50))\n" +
      floor + objects + "))\n";

    std::filesystem::path const path = std::filesystem::temp_directory_path() / "pingus-world-test.pingus";
    std::ofstream(path) << level;
    PingusLevel plf(Pathname(path.string(), Pathname::SYSTEM_PATH));
    return std::make_unique<World>(plf);
  }

  static void run(World& world, int ticks)
  {
    for (int i = 0; i < ticks; ++i) {
      world.update();
    }
  }

  static std::string digging_effects(World& world)
  {
    Snapshot archive;
    world.get_pingu_particle_holder()->snapshot_dig_effects(archive);
    return std::move(archive).finish();
  }
};

} // namespace

TEST_F(WorldTest, snapshot_replays_next_500_ticks)
{
  struct Trial { char const* demo; int tick; };
  for (auto const& trial : {
         Trial{"perfect/digger-tutorial2-grumbel", 455},
         Trial{"perfect/basher-tutorial-grumbel", 1030},
         Trial{"perfect/miner-tutorial2-grumbel", 1681},
         Trial{"perfect/snow9-grumbel", 690},
         Trial{"perfect/snow10-grumbel", 787},
         Trial{"wins/halloween1-grumbel", 1082},
         Trial{"wins/halloween1-grumbel", 4505},
         Trial{"wins/halloween2-grumbel", 1470}})
  {
    SCOPED_TRACE(trial.demo);
    SCOPED_TRACE(trial.tick);
    PingusDemo demo(Pathname(std::string("tests/demos/") + trial.demo + ".pingus-demo", Pathname::SYSTEM_PATH));
    PingusLevel level(demo.get_levelname(), Pathname("levels/" + demo.get_levelname() + ".pingus"));
    auto const events = demo.get_events();
    auto advance = [&](Server& server, int until) {
      while (server.get_time() < until)
      {
        ASSERT_FALSE(server.is_finished());
        server.update();
        for (auto const& event : events)
          if (event.time_stamp == server.get_time())
          {
            ASSERT_TRUE(event.send(&server));
          }
      }
    };

    Server original(level, false);
    advance(original, trial.tick);
    auto const saved = original.save_snapshot();
    advance(original, trial.tick + 500);

    auto restored = Server::load_snapshot(level, saved);
    ASSERT_EQ(restored->get_time(), trial.tick);
    EXPECT_TRUE(saved == restored->save_snapshot());
    advance(*restored, trial.tick + 500);
    EXPECT_EQ(hash_game_state(original), hash_game_state(*restored));
    EXPECT_EQ(hash_terrain(*original.get_world()), hash_terrain(*restored->get_world()));
    EXPECT_TRUE(original.save_snapshot() == restored->save_snapshot());
  }
}

TEST_F(WorldTest, invalid_snapshots_leave_live_server_untouched)
{
  PingusLevel level(Pathname("levels/tutorial/snow10-grumbel.pingus"));
  Server server(level, false);
  for (int i = 0; i < 500; ++i) server.update();
  server.send_armageddon_event();
  for (int i = 0; i < 8; ++i) server.update();
  std::string const data = server.save_snapshot();
  EXPECT_THROW(Server::load_snapshot(level, data.substr(0, data.size()/2)), std::runtime_error);
  auto damaged = data;
  damaged[data.size()/2] ^= 1;
  EXPECT_THROW(Server::load_snapshot(level, damaged), std::runtime_error);
  PingusLevel other(Pathname("levels/tutorial/snow8-grumbel.pingus"));
  EXPECT_THROW(Server::load_snapshot(other, data), std::runtime_error);
  EXPECT_TRUE(server.save_snapshot() == data);

  auto restored = Server::load_snapshot(level, data);
  for (int i = 0; i < 500 && !server.is_finished(); ++i)
  {
    ASSERT_FALSE(restored->is_finished());
    server.update();
    restored->update();
  }
  EXPECT_TRUE(restored->is_finished());
  EXPECT_TRUE(server.save_snapshot() == restored->save_snapshot());
}

TEST_F(WorldTest, undo_only_removes_the_last_accepted_input)
{
  PingusLevel level(Pathname("levels/tutorial/snow10-grumbel.pingus"));
  auto server = std::make_unique<Server>(level, false);
  server->enable_history();
  for (int i = 0; i < 587; ++i) server->update();
  EXPECT_FALSE(server->undo());
  auto const before = server->save_snapshot();
  Pingu* pingu = server->get_world()->get_pingus()->get_pingu(1);
  ASSERT_NE(pingu, nullptr);
  ASSERT_TRUE(server->send_pingu_action_event(pingu, ActionName::BASHER));
  auto const first = server->save_snapshot();
  server->send_armageddon_event();
  EXPECT_FALSE(server->send_pingu_action_event(pingu, ActionName::CLIMBER));
  for (int i = 0; i < 140; ++i) server->update();

  server = server->undo();
  ASSERT_TRUE(server);
  EXPECT_TRUE(first == server->save_snapshot());
  server = server->undo();
  ASSERT_TRUE(server);
  EXPECT_TRUE(before == server->save_snapshot());
  EXPECT_FALSE(server->undo());
}

TEST_F(WorldTest, rewind_replays_inputs_and_discards_the_future)
{
  PingusLevel level(Pathname("levels/tutorial/snow10-grumbel.pingus"));
  auto server = std::make_unique<Server>(level, false);
  server->enable_history();
  for (int i = 0; i < 587; ++i) server->update();
  auto const before = server->save_snapshot();
  auto* pingu = server->get_world()->get_pingus()->get_pingu(1);
  ASSERT_NE(pingu, nullptr);
  ASSERT_TRUE(server->send_pingu_action_event(pingu, ActionName::BASHER));
  for (int i = 0; i < 9; ++i) server->update();
  auto const expected = server->save_snapshot();
  for (int i = 0; i < 250; ++i) server->update();
  server->send_armageddon_event();
  server = server->rewind(250);
  ASSERT_TRUE(server);
  EXPECT_TRUE(expected == server->save_snapshot());
  server = server->undo();
  ASSERT_TRUE(server);
  EXPECT_TRUE(before == server->save_snapshot());
  server->send_armageddon_event();
  for (int i = 0; i < 300; ++i) server->update();
  server = server->undo();
  ASSERT_TRUE(server);
  EXPECT_TRUE(before == server->save_snapshot());
  EXPECT_FALSE(server->undo());
}

TEST_F(WorldTest, rewind_stops_at_oldest_retained_checkpoint)
{
  PingusLevel level(Pathname("levels/tutorial/snow10-grumbel.pingus"));
  Server server(level, false);
  server.enable_history();
  for (int i = 0; i < 3150; ++i) server.update();
  auto restored = server.rewind(5000);
  ASSERT_TRUE(restored);
  EXPECT_EQ(restored->get_time(), 200);
}

TEST_F(WorldTest, background_event_checkpoints_before_the_next_frame)
{
  struct Session final : Screen
  {
    Session() : Screen({640, 480}) {}
    void on_checkpoint() override { ++saves; }
    void draw(pingus::DrawingContext&) override {}
    void update_input(input::Event const&) override {}
    void update(float) override {}
    int saves = 0;
  };

  ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_EVENTS));
  {
    input::SDLDriverFactory factory;
    input::Manager input_manager(factory, {});
    ScreenManager manager(input_manager, {});
    auto session = std::make_shared<Session>();
    manager.push_screen(session);
    SDL_Event event{};
    event.type = SDL_EVENT_WILL_ENTER_BACKGROUND;
    EXPECT_TRUE(SDL_PushEvent(&event));
    EXPECT_EQ(session->saves, 1);
    SDL_FlushEvent(event.type);
  }
  SDL_QuitSubSystem(SDL_INIT_EVENTS);
}

TEST_F(WorldTest, resume_file_restores_view_and_level_and_rejects_bad_data)
{
  namespace fs = std::filesystem;
  auto const dir = fs::temp_directory_path() / ("pingus-resume-" + std::to_string(std::random_device{}()));
  ASSERT_TRUE(fs::create_directory(dir));
  auto const file = (dir / "resume.dat").string();
  EXPECT_FALSE(ResumeState::load(file).server);
  PingusLevel level("tutorial/snow10-grumbel", Pathname("levels/tutorial/snow10-grumbel.pingus"));
  Server original(level, false);
  for (int i = 0; i < 250; ++i) original.update();
  ResumeState::save(file, original, {-1033, -321, 1.5f, false}, ActionName::FLOATER);
  auto saved = ResumeState::load(file);
  ASSERT_TRUE(saved.server);
  EXPECT_EQ(saved.server->get_plf().get_source(), level.get_source());
  EXPECT_EQ(saved.view.x, -1033);
  EXPECT_EQ(saved.view.y, -321);
  EXPECT_EQ(saved.view.scale, 1.5f);
  EXPECT_EQ(saved.selection, ActionName::FLOATER);
  EXPECT_TRUE(original.save_snapshot() == saved.server->save_snapshot());

  auto data = System::read_file(file);
  System::write_file(file, data.substr(0, data.size() - 1));
  EXPECT_THROW(ResumeState::load(file), std::runtime_error);
  data.at(20) ^= 1;
  System::write_file(file, data);
  EXPECT_THROW(ResumeState::load(file), std::runtime_error);

  auto const external = dir / "external.pingus";
  fs::copy_file(level.get_source().get_sys_path(), external);
  Server other(PingusLevel(Pathname(external.string(), Pathname::SYSTEM_PATH)), false);
  ResumeState::save(file, other, {}, ActionName::BASHER);
  EXPECT_TRUE(ResumeState::load(file).server);
  std::ofstream(external, std::ios::app) << " ";
  EXPECT_THROW(ResumeState::load(file), std::runtime_error);
  fs::remove_all(dir);
}

TEST_F(WorldTest, pingus_walk_on_floor)
{
  auto world = make_world("", 1);
  run(*world, 300);
  PinguHolder* pingus = world->get_pingus();
  ASSERT_EQ(pingus->get_number_of_released(), 1);
  Pingu* pingu = pingus->get_pingu(0);
  ASSERT_NE(pingu, nullptr);
  EXPECT_EQ(pingu->get_action(), ActionName::WALKER);
  EXPECT_EQ(pingu->get_pos().y(), 149.0f);
  EXPECT_GT(pingu->get_pos().x(), 100.0f);
}

TEST_F(WorldTest, blocker_at_top_of_walkable_step)
{
  auto world = make_world("");
  run(*world, 280);
  for (int x = 170; x <= 220; ++x)
    for (int y = 145; y < 150; ++y)
      world->get_colmap()->put(x, y);

  Pingu* blocker = world->get_pingus()->get_pingu(0);
  Pingu* walker = world->get_pingus()->get_pingu(1);
  ASSERT_NE(blocker, nullptr);
  ASSERT_NE(walker, nullptr);
  blocker->set_pos(220, 144);
  ASSERT_TRUE(blocker->request_set_action(ActionName::BLOCKER));
  walker->set_pos(240, 149);
  walker->direction().left();
  run(*world, 30);
  EXPECT_EQ(blocker->get_action(), ActionName::BLOCKER);
  EXPECT_GT(walker->get_x(), blocker->get_x());
  EXPECT_TRUE(walker->direction().is_right());
}

TEST_F(WorldTest, metal_sound_is_reserved_for_terrain)
{
  auto recorder = std::make_unique<Recorder>();
  auto& sounds = recorder->sounds;
  sound::PingusSound::init(std::move(recorder));
  sound_event("action-assigned").play();
  EXPECT_TRUE(sounds.empty());
  sound_event("action-rejected").play();
  EXPECT_EQ(sounds, std::vector<std::string>{"reject"});
  for (auto event : {"action-unavailable", "history-unavailable", "route-blocked"})
  {
    EXPECT_NE(sound_event(event).name, "chink");
  }
  sound_event("metal-hit").play();
  EXPECT_EQ(sounds, (std::vector<std::string>{"reject", "chink"}));
  sound::PingusSound::init(std::make_unique<sound::PingusSoundDummy>());
}

TEST_F(WorldTest, digging_effects_follow_strikes_and_expire_after_stopping)
{
  for (auto action : {ActionName::DIGGER, ActionName::MINER})
  {
    SCOPED_TRACE(ActionName::to_string(action));
    int const workers = action == ActionName::DIGGER ? 3 : 2;
    auto world = make_world("", workers);
    run(*world, 350);
    Surface wall(240, 60);
    ASSERT_TRUE(SDL_FillSurfaceRect(wall.get_surface(), nullptr, 0xffffffff));
    world->get_gfx_map()->put(wall, 200, 90);
    for (int y = 90; y < 150; ++y)
      for (int x = 200; x < 440; ++x)
        world->get_colmap()->put(x, y);

    for (int id = 0; id < workers; ++id)
    {
      Pingu* worker = world->get_pingus()->get_pingu(id);
      ASSERT_NE(worker, nullptr);
      worker->set_pos(240 + id * 80, 89);
      if (id == 1) worker->direction().left();
      ASSERT_TRUE(worker->request_set_action(id == 2 ? ActionName::MINER : action));
    }

    auto recorder = std::make_unique<Recorder>();
    auto& sounds = recorder->sounds;
    sound::PingusSound::init(std::move(recorder));
    auto const initial = digging_effects(*world);
    auto const random = world->get_fx_random().peek();
    run(*world, action == ActionName::DIGGER ? 4 : 16);
    EXPECT_EQ(sounds, std::vector<std::string>{action == ActionName::DIGGER ? "drill" : "pick"});
    run(*world, 7);
    EXPECT_NE(digging_effects(*world), initial);
    EXPECT_EQ(sounds.size(), 1u);
    if (action == ActionName::DIGGER)
    {
      // The pair of drills must not drown out the miner at tick 16.
      run(*world, 5);
      EXPECT_EQ(sounds, (std::vector<std::string>{"drill", "drill", "pick"}));
    }
    else
    {
      run(*world, 11);
      EXPECT_EQ(digging_effects(*world), initial);
      run(*world, 20);
      EXPECT_EQ(sounds, (std::vector<std::string>{"pick", "pick"}));
    }
    auto const before_stop = sounds.size();
    for (int id = 0; id < workers; ++id)
      world->get_pingus()->get_pingu(id)->set_action(ActionName::WALKER);
    run(*world, 18);
    EXPECT_EQ(digging_effects(*world), initial);
    EXPECT_EQ(sounds.size(), before_stop);
    EXPECT_EQ(world->get_fx_random().peek(), random);
    sound::PingusSound::init(std::make_unique<sound::PingusSoundDummy>());
  }
}

TEST_F(WorldTest, basher_kicks_up_chips_only_when_striking_a_wall)
{
  for (bool left : {false, true})
  {
    SCOPED_TRACE(left);
    auto world = make_world("", 1);
    run(*world, 250);
    auto* worker = world->get_pingus()->get_pingu(0);
    ASSERT_NE(worker, nullptr);
    worker->set_pos(320, 149);
    if (left) worker->direction().left();

    // The first punch falls short. The second just reaches the wall.
    int const edge = left ? 293 : 346;
    Surface wall(1, 30);
    ASSERT_TRUE(SDL_FillSurfaceRect(wall.get_surface(), nullptr, 0xffffffff));
    world->get_gfx_map()->put(wall, edge, 120);
    for (int y = 120; y < 150; ++y)
      world->get_colmap()->put(edge, y);

    auto const initial = digging_effects(*world);
    ASSERT_TRUE(worker->request_set_action(ActionName::BASHER));
    auto recorder = std::make_unique<Recorder>();
    auto& sounds = recorder->sounds;
    sound::PingusSound::init(std::move(recorder));
    run(*world, 12);
    EXPECT_EQ(digging_effects(*world), initial);
    EXPECT_TRUE(sounds.empty());
    run(*world, 18);
    EXPECT_EQ(world->get_colmap()->getpixel(edge, 132), Groundtype::GP_NOTHING);
    EXPECT_NE(digging_effects(*world), initial);
    run(*world, 18);
    EXPECT_EQ(digging_effects(*world), initial);
    EXPECT_EQ(sounds, std::vector<std::string>{"bash"});
    sound::PingusSound::init(std::make_unique<sound::PingusSoundDummy>());
  }
}

TEST_F(WorldTest, miner_exiting_wall_keeps_visible_and_solid_terrain_aligned)
{
  for (bool left : {false, true})
  {
    SCOPED_TRACE(left);
    auto world = make_world("", 1);
    run(*world, 250);
    Surface wall(80, 60);
    ASSERT_TRUE(SDL_FillSurfaceRect(wall.get_surface(), nullptr, 0xffffffff));
    auto* ground = world->get_gfx_map();
    auto* map = world->get_colmap();
    ground->put(wall, 200, 90);
    for (int y = 90; y < 150; ++y)
      for (int x = 200; x < 280; ++x)
        map->put(x, y);

    Pingu* miner = world->get_pingus()->get_pingu(0);
    ASSERT_NE(miner, nullptr);
    miner->set_pos(240, 89);
    if (left) miner->direction().left();
    ASSERT_TRUE(miner->request_set_action(ActionName::MINER));
    run(*world, 170);
    EXPECT_NE(miner->get_action(), ActionName::MINER);
    EXPECT_EQ(map->getpixel(240, 90), Groundtype::GP_NOTHING);
    EXPECT_EQ(map->getpixel(240, 149), Groundtype::GP_GROUND);
    int mismatches = 0;
    for (int y = 90; y < 150; ++y)
      for (int x = 200; x < 280; ++x)
        if ((ground->get_pixel(x, y).a != 0) != (map->getpixel(x, y) != Groundtype::GP_NOTHING))
          ++mismatches;
    EXPECT_EQ(mismatches, 0);
  }
}

TEST_F(WorldTest, jumper_landing_on_walkable_step)
{
  // Move the step one pixel at a time across the landing point.
  for (int direction : {-1, 1})
  {
    SCOPED_TRACE(direction);
    for (int distance = 179; distance <= 186; ++distance)
    {
      SCOPED_TRACE(distance);
      auto world = make_world("", 1);
      run(*world, 250);
      for (int offset = distance; offset < 240; ++offset)
        for (int y = 145; y < 150; ++y)
          world->get_colmap()->put(320 + direction * offset, y);

      Pingu* jumper = world->get_pingus()->get_pingu(0);
      ASSERT_NE(jumper, nullptr);
      jumper->set_pos(320, 149);
      if (direction < 0) jumper->direction().left();
      ASSERT_TRUE(jumper->request_set_action(ActionName::JUMPER));
      run(*world, 60);
      EXPECT_EQ(jumper->get_action(), ActionName::WALKER);
      EXPECT_EQ(static_cast<int>(jumper->direction()), direction);
      EXPECT_EQ(jumper->get_yi(), 144);
    }
  }
}

TEST_F(WorldTest, jumper_still_bounces_off_high_wall)
{
  auto world = make_world("", 1);
  run(*world, 250);
  for (int y = 90; y < 150; ++y)
    world->get_colmap()->put(282, y);

  Pingu* jumper = world->get_pingus()->get_pingu(0);
  ASSERT_NE(jumper, nullptr);
  jumper->set_pos(100, 149);
  ASSERT_TRUE(jumper->request_set_action(ActionName::JUMPER));
  run(*world, 60);
  EXPECT_EQ(jumper->get_action(), ActionName::WALKER);
  EXPECT_TRUE(jumper->direction().is_left());
  EXPECT_LT(jumper->get_x(), 282);
}

TEST_F(WorldTest, indexed_ground_preserves_transparent_pixels)
{
  auto world = make_world(
    "(groundpiece (type \"ground\") (position 30 20 0)"
    " (surface (image \"groundpieces/ground/crystal/column\") (modifier \"ROT0\")))");
  CollisionMap const& map = *world->get_colmap();
  // The column narrows by four pixels below its eight-pixel cap.
  EXPECT_EQ(map.getpixel(30, 27), Groundtype::GP_GROUND);
  EXPECT_EQ(map.getpixel(30, 28), Groundtype::GP_NOTHING);
  EXPECT_EQ(map.getpixel(34, 28), Groundtype::GP_GROUND);
}

TEST_F(WorldTest, indexed_removal_preserves_transparent_corners)
{
  GroundMap ground(64, 64);
  Surface tile(64, 64);

  // The basher uses an 8-bit PNG and the digger uses a packed 1-bit PNG.
  for (auto const* name : {"pingus/common/bash_radius", "pingus/common/digger_radius"})
  {
    SCOPED_TRACE(name);
    CollisionMask mask(name);
    Surface const src = mask.get_surface();
    ASSERT_TRUE(SDL_FillSurfaceRect(tile.get_surface(), nullptr, 0xffffffff));
    ground.put_alpha_surface(tile, src, 0, 0, 0, 0);
    EXPECT_EQ(src.get_pixel(0, 0).a, 0);
    EXPECT_EQ(mask.get_data()[0], 0);
    EXPECT_EQ(tile.get_pixel(0, 0).a, 255);
    EXPECT_EQ(mask.get_data()[9], 1);
    EXPECT_EQ(tile.get_pixel(9, 0).a, 0);
  }
}

TEST_F(WorldTest, indexed_removal_respects_palette_alpha_and_color_key)
{
  Surface src(SDL_CreateSurface(4, 1, SDL_PIXELFORMAT_INDEX8));
  ASSERT_TRUE(src);
  SDL_Palette* palette = SDL_CreateSurfacePalette(src.get_surface());
  ASSERT_NE(palette, nullptr);
  SDL_Color const colors[] = {{0, 0, 0, 255}, {0, 0, 0, 0}, {0, 0, 0, 128}, {0, 0, 0, 255}};
  ASSERT_TRUE(SDL_SetPaletteColors(palette, colors, 0, 4));
  ASSERT_TRUE(SDL_SetSurfaceColorKey(src.get_surface(), true, 3));
  for (uint8_t i = 0; i < 4; ++i)
    src.get_data()[i] = i;

  GroundMap ground(4, 1);
  Surface tile(4, 1);
  ASSERT_TRUE(SDL_FillSurfaceRect(tile.get_surface(), nullptr, 0xffffffff));
  ground.put_alpha_surface(tile, src, 0, 0, 0, 0);
  EXPECT_EQ(tile.get_pixel(0, 0).a, 0);
  EXPECT_EQ(tile.get_pixel(1, 0).a, 255);
  EXPECT_EQ(tile.get_pixel(2, 0).a, 255);
  EXPECT_EQ(tile.get_pixel(3, 0).a, 255);
}

TEST_F(WorldTest, fake_exit_smashes_once_per_trigger)
{
  auto world = make_world("(fake_exit (position 300 151 0))");

  components::FakeExit* fake_exit = nullptr;
  world->get_registry().each<components::FakeExit>([&](ecs::Entity, components::FakeExit& f) {
    fake_exit = &f;
  });
  ASSERT_NE(fake_exit, nullptr);

  run(*world, 1500);

  // both pingus walked into the trap
  EXPECT_EQ(world->get_pingus()->get_number_of_killed(), 2);
  // and it went back to idle afterwards instead of smashing forever
  EXPECT_FALSE(fake_exit->smashing);
  EXPECT_EQ(fake_exit->clock.frame(), 0);
}

TEST_F(WorldTest, action_selection_rejects_missing_slots_and_wraps)
{
  PingusLevel level(Pathname("levels/tutorial/snow10-grumbel.pingus", Pathname::DATA_PATH));
  Server server(level, false);
  ButtonPanel panel(&server, Vector2i(0, 100));
  panel.set_button(1);
  EXPECT_EQ(panel.get_action_name(), ActionName::FLOATER);
  panel.set_button(2);
  panel.set_button(-1);
  EXPECT_EQ(panel.get_action_name(), ActionName::FLOATER);
  panel.next_action();
  EXPECT_EQ(panel.get_action_name(), ActionName::BASHER);
  panel.previous_action();
  EXPECT_EQ(panel.get_action_name(), ActionName::FLOATER);
}

TEST_F(WorldTest, rejected_action_returns_false_and_preserves_inventory)
{
  PingusLevel level(Pathname("levels/tutorial/floater-tutorial-grumbel.pingus", Pathname::DATA_PATH));
  Server server(level, false);
  auto* pingu = server.get_world()->get_pingus()->create_pingu(Vector2f(100, 100), 0);
  ASSERT_NE(pingu, nullptr);
  auto* actions = server.get_action_holder();
  int const before = actions->get_available(ActionName::FLOATER);
  EXPECT_TRUE(server.send_pingu_action_event(pingu, ActionName::FLOATER));
  EXPECT_FALSE(server.send_pingu_action_event(pingu, ActionName::FLOATER));
  EXPECT_FALSE(server.send_pingu_action_event(pingu, ActionName::BASHER));
  EXPECT_EQ(actions->get_available(ActionName::FLOATER), before - 1);
}

TEST_F(WorldTest, scaled_ui_keeps_native_viewport_and_drag_precision)
{
  Display::resize(Size(1600, 1200));
  Display::set_ui_scale(200);
  EXPECT_EQ(Display::get_size(), Size(800, 600));

  PingusLevel level(Pathname("levels/tutorial/basher-tutorial-grumbel.pingus", Pathname::DATA_PATH));
  Server server(level, false);
  gui::GUIManager gui;
  Playback playback;
  auto* view = gui.create<Playfield>(&server, nullptr, gui, playback);
  EXPECT_EQ(view->get_viewport().size(), Size(1600, 1200));
  view->set_viewpoint(960, 600);

  // The two pointer positions lie in the same logical UI unit.
  bool const old_drag = globals::drag_drop_scrolling;
  globals::drag_drop_scrolling = true;
  gui.update(input::makePointerEvent(STANDARD_POINTER, 1200, 400));
  gui.update(input::makeButtonEvent(SECONDARY_BUTTON, input::BUTTON_PRESSED));
  gui.update(input::makePointerEvent(STANDARD_POINTER, 1201, 400));
  gui.update(0.01f);
  EXPECT_EQ(view->get_pos().x(), 959);
  gui.on_mouse_wheel(0, 3);
  EXPECT_EQ(view->get_camera().zoom(), 1);
  gui.update(input::makeButtonEvent(SECONDARY_BUTTON, input::BUTTON_RELEASED));
  auto const picked = view->get_camera().world_at({1201, 400});
  gui.on_mouse_wheel(0, 3);
  EXPECT_EQ(view->get_camera().zoom(), 2);
  EXPECT_EQ(view->get_camera().world_at({1201, 400}), picked);
  // An odd pixel anchor leaves half a world unit visible on each side.
  EXPECT_EQ(view->get_camera().visible().size(), Size(801, 600));
  auto const center = view->get_pos();
  gui.update(input::makeButtonEvent(SECONDARY_BUTTON, input::BUTTON_PRESSED));
  gui.update(input::makePointerEvent(STANDARD_POINTER, 1211, 406));
  gui.update(0.01f);
  EXPECT_EQ(view->get_pos(), center - geom::ioffset(5, 3));
  gui.update(input::makeButtonEvent(SECONDARY_BUTTON, input::BUTTON_RELEASED));
  EXPECT_EQ(Display::get_ui_scale().percent(), 200);
  globals::drag_drop_scrolling = old_drag;

  Display::resize(Size(1024, 768));
  EXPECT_EQ(Display::get_ui_scale().percent(), 125);
  Display::resize(Size(1600, 1200));
  EXPECT_EQ(Display::get_ui_scale().percent(), 200);
  Display::set_ui_scale(100);
  Display::resize(Size(640, 480));
}

/* EOF */
