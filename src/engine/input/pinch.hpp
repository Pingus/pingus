// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_INPUT_PINCH_HPP
#define HEADER_PINGUS_ENGINE_INPUT_PINCH_HPP

#include <cstdint>
#include <optional>
#include <vector>

namespace pingus::input {

/** Turns touch contacts, and the OS pinch gesture, into one anchored zoom.
    Two fingers pan by their midpoint and zoom by the change in span.
    A platform gesture (trackpad) has no midpoint, so the caller supplies
    the pointer as the anchor. */
class PinchRecognizer
{
public:
  struct Sample
  {
    float scale = 1;
    float x = 0;
    float y = 0;
    float dx = 0;
    float dy = 0;
    /** False on the last sample of a gesture. */
    bool active = true;
  };

  /** @p down is false for a lift or a cancelled contact. */
  std::optional<Sample> finger(uint64_t touch, uint64_t id, float x, float y, bool down);

  std::optional<Sample> platform_begin(float x, float y);
  std::optional<Sample> platform_update(float scale, float x, float y);
  std::optional<Sample> platform_end(float x, float y);

  /** Wayland and X11 report a scale relative to the start of the gesture.
      Android, macOS and iOS already report the change since the last update.
      Tests set this; otherwise the video driver is checked on first use. */
  void set_cumulative_platform_scale(bool cumulative);

  bool pinching() const { return m_pinching || m_platform; }

private:
  struct Contact
  {
    uint64_t touch;
    uint64_t id;
    float x;
    float y;
  };

  Contact* find(uint64_t touch, uint64_t id);
  Contact const* find_locked(uint64_t touch, uint64_t id) const;
  bool cumulative_scale();
  std::optional<Sample> end_fingers();

  std::vector<Contact> m_contacts;
  bool m_pinching = false;
  /** After a pair breaks, ignore the fingers still held until fewer than two remain. */
  bool m_latch = false;
  uint64_t m_touch_a = 0;
  uint64_t m_id_a = 0;
  uint64_t m_touch_b = 0;
  uint64_t m_id_b = 0;
  float m_x = 0;
  float m_y = 0;
  float m_span = 0;

  bool m_platform = false;
  float m_platform_scale = 1;
  std::optional<bool> m_cumulative;
};

} // namespace pingus::input

#endif
