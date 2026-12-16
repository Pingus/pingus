// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_FRAME_LAYER_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_FRAME_LAYER_HPP

namespace pingus {

/** An opaque, full-size frame captured on the rendering device.
    Layers belong to the framebuffer that created them. */
class FrameLayer
{
public:
  enum class Effect { Fade, Erase };
  virtual ~FrameLayer() = default;

  /** Composite over the current frame. At progress 0 the layer is
      fully visible, at 1 the underlying frame is fully visible. */
  virtual void composite(Effect effect, float progress) const = 0;
};

} // namespace pingus

#endif
