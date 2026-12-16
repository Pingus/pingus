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

#ifndef HEADER_PINGUS_PINGUS_SERVER_HPP
#define HEADER_PINGUS_PINGUS_SERVER_HPP

#include "pingus/action_holder.hpp"
#include "pingus/pingus_level.hpp"
#include "pingus/server_event.hpp"
#include <memory>
#include <string_view>

namespace pingus {

class Pingu;
class World;
class DemoRecorder;
class GoalManager;
class GameHistory;

/** A abstract server-like class */
class Server
{
protected:
  PingusLevel plf;
  std::unique_ptr<World> world;

  /** Manager class for the number of available actions */
  ActionHolder action_holder;

  std::unique_ptr<GoalManager>  goal_manager;
  std::unique_ptr<std::ostream> demostream;
  std::unique_ptr<GameHistory> history;

public:
  Server(PingusLevel const& arg_plf, bool record_demo);
  ~Server();

  void update();

  /** Interactive play only. A successful seek transfers the history to
      the returned simulation and ends the original demo recording. */
  void enable_history();
  /** End the demo and discard history before unrecorded world edits. */
  void stop_recording();
  std::unique_ptr<Server> undo();
  std::unique_ptr<Server> rewind(int ticks);

  /** Restore into an independent server. Reject mismatched or damaged
      snapshots before replacing a live simulation. */
  std::string save_snapshot();
  static std::unique_ptr<Server> load_snapshot(PingusLevel const& level, std::string_view data);

  PingusLevel get_plf() { return plf; }

  int get_time();

  World* get_world();
  ActionHolder* get_action_holder();

  /** @return true if the server is finished and the game can be
      exited */
  bool is_finished();

  /** set the server into the finshed state, this is used when you
      press ESCAPE inside a game */
  void send_finish_event();
  void send_armageddon_event();
  /** Returns true if the pingu accepted the action. */
  bool send_pingu_action_event(Pingu* pingu, ActionName::Enum action);

private:
  void record(ServerEvent const& event);
  void update_history(ServerEvent const* event = nullptr);

  Server (Server const&);
  Server& operator= (Server const&);
};

} // namespace pingus

#endif

/* EOF */
