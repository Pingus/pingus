// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_RESUME_STATE_HPP
#define HEADER_PINGUS_PINGUS_RESUME_STATE_HPP

#include "engine/display/camera2d.hpp"
#include "pingus/server.hpp"

namespace pingus {

struct ResumeState
{
  std::unique_ptr<Server> server;
  Camera2D::View view;
  ActionName::Enum selection = ActionName::WALKER;

  static std::string filename();
  static ResumeState load(std::string const& file);
  static void save(std::string const& file, Server& server, Camera2D::View view, ActionName::Enum selection);
  static void discard();
};

} // namespace pingus

#endif
