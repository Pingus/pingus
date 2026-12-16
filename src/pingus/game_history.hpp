// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_GAME_HISTORY_HPP
#define HEADER_PINGUS_PINGUS_GAME_HISTORY_HPP

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "pingus/server_event.hpp"

namespace pingus {

class PingusLevel;
class Server;

/** Each interval begins just before the inputs at its first tick. */
class GameHistory
{
public:
  void checkpoint(Server& server);
  void record(ServerEvent const& event);
  std::unique_ptr<Server> undo(PingusLevel const& level);
  std::unique_ptr<Server> rewind(PingusLevel const& level, int tick);

private:
  struct Interval
  {
    int tick;
    std::string snapshot;
    std::vector<ServerEvent> events;
  };

  std::unique_ptr<Server> restore(PingusLevel const& level, size_t index, int tick, size_t event_count);

  std::deque<Interval> m_intervals;
  size_t m_bytes = 0;
};

} // namespace pingus

#endif
