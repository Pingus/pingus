// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_ENGINE_GUI_LIST_SCROLL_HPP
#define HEADER_PINGUS_ENGINE_GUI_LIST_SCROLL_HPP

#include <algorithm>
#include <cmath>

namespace pingus::gui {

/** A viewport of whole rows and its vertical scrollbar, in logical pixels. */
class ListScroll
{
public:
  ListScroll(int visible, int track_height) :
    m_visible(visible),
    m_height(track_height)
  {}

  void reset(int count)
  {
    m_count = count;
    m_first = 0;
    m_remainder = 0;
    m_drag_offset = -1;
  }

  int first() const { return m_first; }
  int end() const { return std::min(m_count, m_first + m_visible); }
  bool scrollable() const { return m_count > m_visible; }
  bool dragging() const { return m_drag_offset >= 0; }

  void scroll(int rows)
  {
    m_first = std::clamp(m_first + rows, 0, maximum());
    m_remainder = 0;
  }

  void wheel(float delta)
  {
    if (dragging()) return;

    // Retain partial ticks from precision wheels, but never bank overscroll.
    float const offset = std::clamp(m_remainder - delta, -static_cast<float>(m_first),
                                    static_cast<float>(maximum() - m_first));
    int const rows = static_cast<int>(offset);
    m_first += rows;
    m_remainder = offset - static_cast<float>(rows);
  }

  int thumb_height() const
  {
    if (!scrollable()) return m_height;
    return std::min(m_height, std::max(16, scale(m_visible, m_height, m_count)));
  }

  int thumb_top() const
  {
    return scrollable() ? scale(m_first, m_height - thumb_height(), maximum()) : 0;
  }

  // Pointer coordinates are relative to the top of the track.
  void press(int y)
  {
    if (!scrollable()) return;
    int const offset = y - thumb_top();
    if (offset < 0)
      scroll(-m_visible);
    else if (offset >= thumb_height())
      scroll(m_visible);
    else
      m_drag_offset = offset;
  }

  void drag(int y)
  {
    int const travel = m_height - thumb_height();
    if (dragging() && travel > 0)
    {
      int const top = std::clamp(y - m_drag_offset, 0, travel);
      m_first = scale(top, maximum(), travel);
      m_remainder = 0;
    }
  }

  void release() { m_drag_offset = -1; }

private:
  static int scale(int value, int range, int total)
  {
    return static_cast<int>(std::round(static_cast<double>(value) * range / total));
  }

  int maximum() const { return std::max(0, m_count - m_visible); }

  int m_visible;
  int m_height;
  int m_count = 0;
  int m_first = 0;
  float m_remainder = 0;
  int m_drag_offset = -1;
};

} // namespace pingus::gui

#endif
