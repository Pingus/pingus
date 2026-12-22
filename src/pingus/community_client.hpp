// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_COMMUNITY_CLIENT_HPP
#define HEADER_PINGUS_PINGUS_COMMUNITY_CLIENT_HPP

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "util/reader.hpp"

struct SDL_Process;

namespace pingus {

/** Runs the community helper (tools/community), which does all networking,
    signature checks and signing outside of the game process. One request is
    active at a time and never blocks the main loop. */
class CommunityClient
{
public:
  using Fields = std::vector<std::pair<std::string, std::string>>;
  using ReplyHandler = std::function<void (ReaderMapping const&)>;
  using ErrorHandler = std::function<void (std::string const&)>;

  /** False when the build does not include the helper. */
  static bool available();

  /** Command line of the helper for the current data and user directories. */
  static std::vector<std::string> default_command();

  explicit CommunityClient(std::vector<std::string> command = default_command());
  ~CommunityClient();

  /** Replaces any active request. Handlers run from update(). */
  void request(std::string const& name, Fields const& fields, ReplyHandler on_reply, ErrorHandler on_error);

  bool busy() const { return m_process != nullptr; }
  void update();

  /** Stop the helper without calling a handler. */
  void cancel();

private:
  void finish();

private:
  std::vector<std::string> m_command;
  SDL_Process* m_process = nullptr;
  std::string m_output;
  ReplyHandler m_on_reply;
  ErrorHandler m_on_error;

private:
  CommunityClient(CommunityClient const&) = delete;
  CommunityClient& operator=(CommunityClient const&) = delete;
};

} // namespace pingus

#endif
