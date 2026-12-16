// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine/screen/screen_transition.hpp"

#include <algorithm>
#include <utility>

namespace pingus {

void
ScreenTransition::start(std::unique_ptr<FrameLayer> layer, FrameLayer::Effect effect)
{
  m_layer = std::move(layer);
  m_effect = effect;
  m_progress = 0;
}

void
ScreenTransition::advance(float delta)
{
  if (!active()) return;
  float const duration = m_effect == FrameLayer::Effect::Erase ? 0.4f : 0.25f;
  m_progress += std::max(0.f, delta) / duration;
  if (m_progress >= 1.f)
    cancel();
}

void
ScreenTransition::draw() const
{
  if (active())
  {
    float const t = m_progress;
    m_layer->composite(m_effect, t * t * (3.f - 2.f * t));
  }
}

} // namespace pingus
