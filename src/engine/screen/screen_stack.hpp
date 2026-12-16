// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_SCREEN_SCREEN_STACK_HPP
#define HEADER_PINGUS_ENGINE_SCREEN_SCREEN_STACK_HPP

#include <memory>
#include <vector>

#include "engine/input/event.hpp"
#include "engine/screen/screen.hpp"

namespace pingus {

using ScreenPtr = std::shared_ptr<Screen>;

/** Only the top screen owns input and simulation time. A change of
    screen ends dispatch immediately, including the rest of the batch. */
class ScreenStack
{
public:
  explicit ScreenStack(Size size) : m_size(size) {}

  ScreenPtr current() const { return empty() ? nullptr : m_screens.back(); }
  bool empty() const { return m_screens.empty(); }
  std::size_t size() const { return m_screens.size(); }

  void resize(Size size);
  void push(ScreenPtr screen);
  void replace(ScreenPtr screen);
  void pop();
  void checkpoint();
  void clear();
  void update(float delta, std::vector<input::Event> const& events);

private:
  void activate();

  Size m_size;
  std::vector<ScreenPtr> m_screens;
};

} // namespace pingus

#endif
