// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_SCREEN_SCREEN_TRANSITION_HPP
#define HEADER_PINGUS_ENGINE_SCREEN_SCREEN_TRANSITION_HPP

#include <memory>

#include "engine/display/frame_layer.hpp"

namespace pingus {

/** The outgoing screen can be destroyed as soon as its layer is captured.
    Progress is driven by the normal frame loop on all platforms. */
class ScreenTransition
{
public:
  bool active() const { return m_layer != nullptr; }
  void start(std::unique_ptr<FrameLayer> layer, FrameLayer::Effect effect);
  void cancel() { m_layer.reset(); }
  void advance(float delta);
  void draw() const;

private:
  std::unique_ptr<FrameLayer> m_layer;
  FrameLayer::Effect m_effect = FrameLayer::Effect::Fade;
  float m_progress = 0;
};

} // namespace pingus

#endif
