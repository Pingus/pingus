// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/community_client.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

#include <SDL3/SDL.h>
#include <logmich/log.hpp>

#include "pingus/path_manager.hpp"
#include "util/system.hpp"

namespace pingus {

namespace {

// Fifty level descriptions stay far below this.
constexpr size_t max_output = 1024 * 1024;

} // namespace

bool
CommunityClient::available()
{
#ifdef PINGUS_COMMUNITY_SCRIPT
  return true;
#else
  return false;
#endif
}

std::vector<std::string>
CommunityClient::default_command()
{
#ifdef PINGUS_COMMUNITY_SCRIPT
  std::vector<std::string> command{PINGUS_COMMUNITY_PYTHON, "-EsB", PINGUS_COMMUNITY_SCRIPT,
                                   "--data", g_path_manager.get_path()};
  // Only the default profile is split into XDG directories, which the
  // helper finds on its own.
  if (System::get_userdir() == System::get_statedir())
    command.insert(command.end(), {"--userdir", System::get_userdir()});
  command.push_back("ui");
  return command;
#else
  return {};
#endif
}

CommunityClient::CommunityClient(std::vector<std::string> command) :
  m_command(std::move(command)),
  m_output(),
  m_on_reply(),
  m_on_error()
{
}

CommunityClient::~CommunityClient()
{
  cancel();
}

void
CommunityClient::request(std::string const& name, Fields const& fields,
                         ReplyHandler on_reply, ErrorHandler on_error)
{
  cancel();

  std::string input = "command=" + name + "\n";
  for (auto const& [key, value] : fields)
  {
    if (value.find('\n') != std::string::npos)
      throw std::invalid_argument("Line break in community request");
    input += key + "=" + value + "\n";
  }

  std::vector<char const*> args;
  for (auto const& arg : m_command)
    args.push_back(arg.c_str());
  args.push_back(nullptr);

  m_output.clear();
  m_on_reply = std::move(on_reply);
  m_on_error = std::move(on_error);
  m_process = m_command.empty() ? nullptr : SDL_CreateProcess(args.data(), true);
  if (!m_process)
  {
    log_error("Cannot start community helper: {}", SDL_GetError());
    m_on_error("Cannot start the community helper");
    return;
  }

  // Requests are much smaller than a pipe buffer. Closing the pipe marks the end.
  SDL_IOStream* const stream = SDL_GetProcessInput(m_process);
  if (SDL_WriteIO(stream, input.data(), input.size()) != input.size())
    log_error("Cannot write to community helper: {}", SDL_GetError());
  SDL_CloseIO(stream);
}

void
CommunityClient::update()
{
  if (!m_process)
    return;

  SDL_IOStream* const stream = SDL_GetProcessOutput(m_process);
  std::array<char, 4096> buffer;
  while (size_t const count = SDL_ReadIO(stream, buffer.data(), buffer.size()))
  {
    m_output.append(buffer.data(), count);
    if (m_output.size() > max_output)
    {
      cancel();
      m_on_error("The community helper sent too much data");
      return;
    }
  }

  // The helper closes its output only by exiting.
  if (SDL_GetIOStatus(stream) != SDL_IO_STATUS_NOT_READY && SDL_WaitProcess(m_process, false, nullptr))
    finish();
}

void
CommunityClient::finish()
{
  SDL_DestroyProcess(m_process);
  m_process = nullptr;

  // A handler may start the next request, which replaces both members.
  auto const on_reply = std::move(m_on_reply);
  auto const on_error = std::move(m_on_error);

  ReaderDocument document;
  std::string error;
  try
  {
    document = ReaderDocument::from_string(prio::Format::SEXPR, m_output, prio::ErrorHandler::THROW,
                                           "community helper");
    if (document.get_name() != "pingus-community")
      throw std::runtime_error("unexpected document " + document.get_name());
    document.get_mapping().read("error", error);
  }
  catch (std::exception const& err)
  {
    log_error("Invalid reply from community helper: {}", err.what());
    error = "The community helper failed. See the log for details";
  }

  if (error.empty())
    on_reply(document.get_mapping());
  else
    on_error(error);
}

void
CommunityClient::cancel()
{
  if (!m_process)
    return;
  SDL_KillProcess(m_process, true);
  SDL_WaitProcess(m_process, true, nullptr);
  SDL_DestroyProcess(m_process);
  m_process = nullptr;
}

} // namespace pingus
