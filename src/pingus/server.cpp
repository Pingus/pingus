// Pingus - A free Lemmings clone
// Copyright (C) 1999 Ingo Ruhnke <grumbel@gmail.com>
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

#include "pingus/server.hpp"

#include <fstream>
#include <time.h>

#include <logmich/log.hpp>

#include "pingus/game_history.hpp"
#include "pingus/goal_manager.hpp"
#include "pingus/pingu.hpp"
#include "pingus/world.hpp"
#include "util/writer.hpp"
#include "util/system.hpp"

namespace pingus {

namespace {

std::string get_date_string()
{
  char buffer[32];
  time_t curtime;
  struct tm *loctime;
  curtime = time (nullptr);
  loctime = localtime(&curtime);
  strftime(buffer, 32, "%Y%m%d-%H%M%S", loctime);

  return std::string(buffer);
}

std::unique_ptr<std::ostream> get_demostream(PingusLevel const& plf)
{
  std::string flat_levelname = plf.get_resname();

  // 'Flatten' the levelname so that we don't need directories
  for (std::string::iterator i = flat_levelname.begin(); i != flat_levelname.end(); ++i)
    if (*i == '/')
      *i = '_';

  std::string filename = System::get_userdir() + "demos/" + flat_levelname + "-" + get_date_string() + ".pingus-demo";

  std::unique_ptr<std::ofstream> out(new std::ofstream(filename.c_str()));

  if (!(*out))
  {
    log_error("DemoRecorder: Error: Couldn't write DemoFile '{}', demo recording will be disabled", filename);
    return std::unique_ptr<std::ostream>();
  }
  else
  {
    log_info("DemoRecorder: Writing demo to: {}", filename);

    // Write file header
    Writer writer(*out);
    writer.begin_mapping("level");
    writer.write("name", plf.get_resname());
    writer.write("checksum", plf.get_checksum());
    writer.end_mapping();
    *out << std::endl;
    return std::unique_ptr<std::ostream>(out.release());
  }
}

} // namespace

Server::Server(PingusLevel const& arg_plf, bool record_demo) :
  plf(arg_plf),
  world(new World (plf)),
  action_holder (plf),
  goal_manager(new GoalManager(this)),
  demostream()
{
  if (record_demo)
  {
    demostream = get_demostream(plf);
  }
}

Server::~Server()
{
  stop_recording();
}

void
Server::stop_recording()
{
  history.reset();
  if (demostream)
  {
    (*demostream) << "(end (time " << get_time() << "))" << std::endl;
    demostream.reset();
  }
}

World*
Server::get_world()
{
  return world.get();
}

void
Server::update()
{
  world->update();
  goal_manager->update();
  if (history) update_history();
}

void
Server::send_armageddon_event()
{
  auto const event = ServerEvent::make_armageddon_event(get_time());
  record(event);
  world->armageddon();
  if (history) update_history(&event);
}

bool
Server::send_pingu_action_event (Pingu* pingu, ActionName::Enum action)
{
  auto const event = ServerEvent::make_pingu_action_event(get_time(), pingu->get_id(), pingu->get_pos(), action);

  if (action_holder.pop_action(action))
  {
    if (pingu->request_set_action(action))
    {
      record(event);
      if (history) update_history(&event);
      return true;
    }

    action_holder.push_action(action);
  }
  return false;
}

void
Server::enable_history()
{
  if (history) return;
  history = std::make_unique<GameHistory>();
  update_history();
}

void
Server::update_history(ServerEvent const* event)
{
  try
  {
    if (event) history->record(*event);
    else history->checkpoint(*this);
  }
  catch (std::exception const& error)
  {
    log_warn("Disabling rewind: {}", error.what());
    history.reset();
  }
}

std::unique_ptr<Server>
Server::undo()
{
  if (!history) return {};
  auto result = history->undo(plf);
  if (result) result->history = std::move(history);
  return result;
}

std::unique_ptr<Server>
Server::rewind(int ticks)
{
  if (!history || ticks <= 0) return {};
  auto result = history->rewind(plf, get_time() - ticks);
  if (result) result->history = std::move(history);
  return result;
}

void
Server::record(ServerEvent const& event)
{
  if (demostream)
    event.write(*demostream);
}

bool
Server::is_finished()
{
  return goal_manager->is_finished();
}

ActionHolder*
Server::get_action_holder()
{
  return &action_holder;
}

int
Server::get_time()
{
  return get_world()->get_time();
}

void
Server::send_finish_event()
{
  record(ServerEvent::make_finish_event(get_time()));
  goal_manager->set_abort_goal();
}

} // namespace pingus

/* EOF */
