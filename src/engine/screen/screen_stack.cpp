// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine/screen/screen_stack.hpp"

#include <utility>

namespace pingus {

void
ScreenStack::resize(Size size)
{
  m_size = size;
  if (auto screen = current())
    screen->resize(size);
}

void
ScreenStack::activate()
{
  if (auto screen = current())
  {
    if (screen->get_size() != m_size)
      screen->resize(m_size);
    screen->on_startup();
  }
}

void
ScreenStack::push(ScreenPtr screen)
{
  if (auto previous = current())
    previous->on_suspend();
  m_screens.push_back(std::move(screen));
  activate();
}

void
ScreenStack::pop()
{
  if (empty()) return;
  m_screens.pop_back();
  activate();
}

void
ScreenStack::checkpoint()
{
  // A paused game may be covered by an overlay.
  for (auto const& screen : m_screens)
    screen->on_checkpoint();
}

void
ScreenStack::clear()
{
  m_screens.clear();
}

void
ScreenStack::replace(ScreenPtr screen)
{
  if (!empty())
    m_screens.pop_back();
  m_screens.push_back(std::move(screen));
  activate();
}

void
ScreenStack::update(float delta, std::vector<input::Event> const& events)
{
  // Hold a reference while a callback may pop or replace its own screen.
  auto const screen = current();
  if (!screen) return;
  for (auto const& event : events)
  {
    screen->update_input(event);
    if (screen != current()) return;
  }
  screen->update(delta);
}

} // namespace pingus
