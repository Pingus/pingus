// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/game_history.hpp"

#include <algorithm>
#include <stdexcept>

#include "engine/sound/sound.hpp"
#include "pingus/server.hpp"

namespace pingus {

void
GameHistory::checkpoint(Server& server)
{
  constexpr size_t max_bytes = 32 * 1024 * 1024;
  constexpr size_t max_intervals = 30;
  constexpr int interval = 100;
  int const tick = server.get_time();
  if (!m_intervals.empty() && tick - m_intervals.back().tick < interval) return;

  auto data = server.save_snapshot();
  if (data.size() > max_bytes)
    throw std::runtime_error("Snapshot exceeds rewind memory budget");

  while (m_intervals.size() >= max_intervals || m_bytes + data.size() > max_bytes)
  {
    m_bytes -= m_intervals.front().snapshot.size();
    m_intervals.pop_front();
  }
  m_bytes += data.size();
  m_intervals.push_back({tick, std::move(data), {}});
}

void
GameHistory::record(ServerEvent const& event)
{
  if (m_intervals.empty()) throw std::logic_error("Rewind needs an initial checkpoint");
  // Paused input can produce arbitrarily many events at the same tick.
  auto& events = m_intervals.back().events;
  if (events.size() >= 1024)
    throw std::runtime_error("Too many inputs in a rewind interval");
  events.push_back(event);
}

std::unique_ptr<Server>
GameHistory::undo(PingusLevel const& level)
{
  for (size_t i = m_intervals.size(); i > 0; --i)
  {
    auto const& events = m_intervals[i - 1].events;
    if (!events.empty())
      return restore(level, i - 1, events.back().time_stamp, events.size() - 1);
  }
  return {};
}

std::unique_ptr<Server>
GameHistory::rewind(PingusLevel const& level, int tick)
{
  if (m_intervals.empty()) return {};
  tick = std::max(tick, m_intervals.front().tick);
  size_t index = m_intervals.size() - 1;
  while (m_intervals[index].tick > tick) --index;
  auto const& events = m_intervals[index].events;
  auto const end = std::upper_bound(events.begin(), events.end(), tick,
    [](int t, ServerEvent const& event) { return t < event.time_stamp; });
  return restore(level, index, tick, static_cast<size_t>(end - events.begin()));
}

std::unique_ptr<Server>
GameHistory::restore(PingusLevel const& level, size_t index, int tick, size_t event_count)
{
  // Recreate only the last partial interval. Do not play historical
  // sounds or append replayed actions to the live demo or input history.
  sound::SilenceEffects quiet;
  auto& base = m_intervals[index];
  auto result = Server::load_snapshot(level, base.snapshot);
  for (size_t i = 0; i < event_count; ++i)
  {
    auto const& event = base.events[i];
    while (result->get_time() < event.time_stamp) result->update();
    if (!event.send(result.get()))
      throw std::runtime_error("Rewind input no longer matches the simulation");
  }
  while (result->get_time() < tick) result->update();

  // Only discard the future once the complete replay has succeeded.
  base.events.resize(event_count);
  while (m_intervals.size() > index + 1)
  {
    m_bytes -= m_intervals.back().snapshot.size();
    m_intervals.pop_back();
  }
  return result;
}

} // namespace pingus
