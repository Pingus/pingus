// Pingus - A free Lemmings clone
// Copyright (C) 2000 Ingo Ruhnke <grumbel@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#include "pingus/screens/game_session.hpp"

#include <logmich/log.hpp>

#include "engine/display/display.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/screen/screen_manager.hpp"
#include "pingus/server.hpp"

#include "engine/sound/sound.hpp"
#include "pingus/components/button_panel.hpp"
#include "pingus/components/pingus_counter.hpp"
#include "pingus/components/playfield.hpp"
#include "pingus/components/smallmap.hpp"
#include "pingus/components/time_display.hpp"
#include "pingus/event_name.hpp"
#include "pingus/globals.hpp"
#include "pingus/game_time.hpp"
#include "pingus/pingu_holder.hpp"
#include "pingus/resume_state.hpp"
#include "pingus/savegame_manager.hpp"
#include "pingus/screens/result_screen.hpp"
#include "pingus/world.hpp"

namespace pingus {

GameSession::GameSession(PingusLevel const& arg_plf, bool arg_show_result_screen) :
  GameSession(std::make_unique<Server>(arg_plf, true), arg_show_result_screen)
{}

GameSession::GameSession(std::unique_ptr<Server> simulation, bool show_result) :
  show_result_screen(show_result),
  server(std::move(simulation)),
  world_delay(),
  button_panel(),
  pcounter(),
  playfield(),
  small_map(),
  armageddon_button(),
  forward_button(),
  pause_button(),
  playback(),
  single_step(false)
{
  log_debug("GameSession");
  // Developer tools can directly paint terrain and spawn Pingus outside
  // the input stream. Such changes cannot be replayed between snapshots.
  if (!globals::developer_mode) server->enable_history();

  playfield = gui_manager->create<Playfield>(get_server(), this, *gui_manager);

  pcounter = gui_manager->create<PingusCounter>(get_server());
  small_map = gui_manager->create<SmallMap>(get_server(), playfield, Rect(geom::ipoint(5, size.height() - 105), Size(175, 100)));

  button_panel = gui_manager->create<ButtonPanel>(get_server(), Vector2i(0, (size.height() - 150)/2));
  gui_manager->create<TimeDisplay>(this);

  armageddon_button = gui_manager->create<ArmageddonButton>(get_server(), Display::get_width() - 40, Display::get_height() - 62);
  forward_button = gui_manager->create<ForwardButton>(this, Display::get_width() - 40 * 2, Display::get_height() - 62);
  pause_button = gui_manager->create<PauseButton>(this, Display::get_width() - 40 * 3, Display::get_height() - 62);
}

GameSession::~GameSession()
{
}

std::shared_ptr<GameSession>
GameSession::resume()
{
  try
  {
    auto saved = ResumeState::load(ResumeState::filename());
    if (!saved.server) return {};
    auto game = std::make_shared<GameSession>(std::move(saved.server), true);
    game->playfield->restore_view(saved.view);
    game->button_panel->restore_selection(saved.selection);
    game->set_pause(true);
    game->owns_resume = true;
    log_info("Resumed {} at tick {}", game->server->get_plf().get_resname(), game->server->get_time());
    return game;
  }
  catch (std::exception const& error)
  {
    log_warn("Cannot resume game: {}", error.what());
    return {};
  }
}

void
GameSession::on_checkpoint()
{
  single_step = false;
  set_pause(true);
  if (!show_result_screen || server->is_finished()) return;

  try
  {
    ResumeState::save(ResumeState::filename(), *server, playfield->get_camera().view(), get_action_name());
    owns_resume = true;
    log_info("Saved {} at tick {}", server->get_plf().get_resname(), server->get_time());
  }
  catch (std::exception const& error)
  {
    log_error("Cannot save game for resume: {}", error.what());
  }
}

void
GameSession::update_server(float delta)
{
  if (server->is_finished())
  {
    if (owns_resume) ResumeState::discard();
    set_fast_forward(false);
    PinguHolder* pingu_holder = server->get_world()->get_pingus();
    Result result;

    result.plf    = server->get_plf();

    result.saved  = pingu_holder->get_number_of_exited();
    result.killed = pingu_holder->get_number_of_killed();
    result.total  = server->get_plf().get_number_of_pingus();

    result.needed = server->get_plf().get_number_to_save();

    result.max_time  = server->get_plf().get_time();
    result.used_time = server->get_time();

    { // Write the savegame
      Savegame savegame(result.plf.get_resname(),
                        (result.saved >= result.needed) ? Savegame::FINISHED : Savegame::ACCESSIBLE,
                        result.used_time,
                        result.saved);
      SavegameManager::instance()->store(savegame);
    }

    if (show_result_screen)
      ScreenManager::instance()->replace_screen(std::make_shared<ResultScreen>(result));
    else
      ScreenManager::instance()->pop_screen();

  }
  else
  {
    // how much time we have to account for while doing world updates
    int time_passed = int(delta * 1000) + world_delay;
    // how much time each world update represents
    int update_time = globals::game_speed;

    // update the world (and the objects in it) in constant steps to account
    // for the time the previous frame took

    // invariant: world_updates - the number of times the world
    // has been updated during this frame
    int world_updates = 0;

    while ((world_updates+1)*update_time <= time_passed)
    {
      if (!get_pause() || single_step)
      {
        single_step = false;

        if (get_fast_forward())
        {
          for (int i = 0; i < globals::fast_forward_time_scale; ++i)
            server->update();
        }
        else
        {
          server->update();
        }
      }

      world_updates++;
    }
    // save how far behind is the world compared to the actual time
    // so that we can account for that while updating in the next frame
    world_delay = time_passed - (world_updates*update_time);
  }
}

void
GameSession::update(float delta)
{
  update_server(delta);
  GUIScreen::update(delta);
}

void
GameSession::update_input(pingus::input::Event const& event)
{
  GUIScreen::update_input(event);

  //log_info("Events: " << event.get_type ());

  switch (event.type)
  {
    case pingus::input::BUTTON_EVENT_TYPE:
    {
      pingus::input::ButtonEvent const& ev = event.button;

      if (ev.state == pingus::input::BUTTON_PRESSED)
      {
        if (ev.name >= ACTION_1_BUTTON && ev.name <= ACTION_10_BUTTON)
        {
          button_panel->set_button(ev.name - ACTION_1_BUTTON);
        }
        else if (ev.name == ACTION_DOWN_BUTTON)
        {
          button_panel->next_action();
        }
        else if (ev.name == ACTION_UP_BUTTON)
        {
          button_panel->previous_action();
        }
      }
    }
    break;

    case pingus::input::POINTER_EVENT_TYPE:
    case pingus::input::MOUSE_WHEEL_EVENT_TYPE:
      // Ignore, is handled in GUIScreen
      break;

    case pingus::input::AXIS_EVENT_TYPE:
      // ???
      process_axis_event (event.axis);
      break;

    case pingus::input::SCROLLER_EVENT_TYPE:
      process_scroll_event(event.scroll);
      break;

    case pingus::input::KEYBOARD_EVENT_TYPE:
      if (event.keyboard.state)
      {
        auto const& key = event.keyboard.keysym;
        if (key.sym == SDLK_Z && (key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)))
          seek(0);
        else if (key.sym == SDLK_BACKSPACE)
          seek((key.mod & SDL_KMOD_SHIFT) ? 1 : GameTime::seconds_to_ticks(5));
        else if (key.sym == SDLK_Z)
          playfield->reset_zoom((key.mod & SDL_KMOD_SHIFT) != 0);
      }
      break;

    case pingus::input::TEXT_INPUT_EVENT_TYPE:
      break;

    default:
      // unhandled event
      log_info("unhandled event: {}", static_cast<int>(event.type));
      break;
  }
}

void
GameSession::seek(int ticks)
{
  try
  {
    auto restored = ticks == 0 ? server->undo() : server->rewind(ticks);
    if (!restored)
    {
      sound::PingusSound::play_sound("chink", 0.35f);
      return;
    }

    // Rebuild the widgets with the replacement world. The old playfield
    // can still hold a pointer to a Pingu that no longer exists.
    auto game = std::make_shared<GameSession>(std::move(restored), show_result_screen);
    game->playfield->restore_view(playfield->get_camera().view());
    game->button_panel->restore_selection(get_action_name());
    game->owns_resume = owns_resume;
    game->keep_music = true;
    game->set_pause(true);
    log_info("Rewound to tick {}", game->server->get_time());
    ScreenManager::instance()->replace_screen(game, false);
  }
  catch (std::exception const& error)
  {
    log_error("Cannot rewind game: {}", error.what());
  }
}

void
GameSession::process_scroll_event (pingus::input::ScrollEvent const& ev)
{
  playfield->scroll(static_cast<int>(-ev.x_delta),
                    static_cast<int>(-ev.y_delta));
}

void
GameSession::process_axis_event (pingus::input::AxisEvent const& /* event */)
{
  // log_info("GameSession::process_axis_event ()");
}

void
GameSession:: on_escape_press()
{
  server->send_finish_event();
}

void
GameSession:: on_pause_press()
{
  set_pause(!get_pause());
}

void
GameSession::on_single_step_press()
{
  if (get_pause())
    sound::PingusSound::play_sound("tick", 0.4f);
  else
    set_pause(true);

  single_step = true;
}

void
GameSession::on_fast_forward_press()
{
  if (get_pause())
  {
    set_pause(false);
  }
  else
  {
    set_fast_forward(true);
  }
}

void
GameSession::on_fast_forward_release()
{
  set_fast_forward(false);
}

void
GameSession::on_armageddon_press()
{
  server->send_armageddon_event();
}

void
GameSession::on_action_axis_move (float move)
{
  if (move > 0)
    button_panel->next_action();
  else if (move < 0)
    button_panel->previous_action();
}

void
GameSession::on_suspend()
{
  // Key and button releases may go to the overlay while we are hidden.
  set_fast_forward(false);
  single_step = false;
  GUIScreen::on_suspend();
}

void
GameSession::on_startup()
{
  if (keep_music)
  {
    keep_music = false;
    return;
  }

  if (globals::developer_mode)
    log_info("Starting Music: {}", server->get_plf().get_music());

  if (server->get_plf().get_music() == "none" ||
      server->get_plf().get_music().empty())
  {
    pingus::sound::PingusSound::stop_music();
  }
  else
  {
    pingus::sound::PingusSound::play_music(server->get_plf().get_music());
  }
}

ActionName::Enum
GameSession::get_action_name() const
{
  return button_panel->get_action_name();
}

void
GameSession::set_fast_forward(bool value)
{
  if (value)
    playback.set_mode(Playback::FastForward);
  else if (get_fast_forward())
    playback.set_mode(Playback::Normal);
}

bool
GameSession::get_fast_forward() const
{
  return playback.mode() == Playback::FastForward;
}

void
GameSession::set_pause(bool value)
{
  if (value)
    playback.set_mode(Playback::Paused);
  else if (get_pause())
    playback.set_mode(Playback::Normal);
}

bool
GameSession::get_pause() const
{
  return playback.mode() == Playback::Paused;
}

void
GameSession::resize(Size const& size_)
{
  GUIScreen::resize(size_);

  playfield->resize();

  armageddon_button->set_rect(Rect(geom::ipoint(size.width() - 40, size.height() - 62),
                                   Size(38, 60)));
  forward_button->set_rect(Rect(geom::ipoint(size.width() - 40*2, size.height() - 62),
                                Size(38, 60)));
  pause_button->set_rect(Rect(geom::ipoint(size.width() - 40*3, size.height() - 62),
                              Size(38, 60)));

  small_map->set_rect(Rect(geom::ipoint(5, size.height() - 105), Size(175, 100)));

  button_panel->set_pos(Vector2i(0, (size.height() - 150)/2));
}

} // namespace pingus

/* EOF */
