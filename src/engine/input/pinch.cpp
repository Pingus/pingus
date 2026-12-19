// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "engine/input/pinch.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <SDL3/SDL_video.h>

namespace pingus::input {
namespace {

constexpr float kMinSpan = 16.f;

float span_of(float ax, float ay, float bx, float by)
{
  return std::hypot(ax - bx, ay - by);
}

float finite_scale(float scale)
{
  if (!std::isfinite(scale) || scale <= 0.f)
    return 1.f;
  return std::clamp(scale, 0.1f, 10.f);
}

} // namespace

PinchRecognizer::Contact*
PinchRecognizer::find(uint64_t touch, uint64_t id)
{
  auto const it = std::find_if(m_contacts.begin(), m_contacts.end(), [&](Contact const& contact) {
    return contact.touch == touch && contact.id == id;
  });
  return it == m_contacts.end() ? nullptr : &*it;
}

PinchRecognizer::Contact const*
PinchRecognizer::find_locked(uint64_t touch, uint64_t id) const
{
  auto const it = std::find_if(m_contacts.begin(), m_contacts.end(), [&](Contact const& contact) {
    return contact.touch == touch && contact.id == id;
  });
  return it == m_contacts.end() ? nullptr : &*it;
}

void
PinchRecognizer::set_cumulative_platform_scale(bool cumulative)
{
  m_cumulative = cumulative;
}

bool
PinchRecognizer::cumulative_scale()
{
  if (!m_cumulative)
  {
    // SDL 3.4 documents pinch.scale as the change since the previous
    // update. The Wayland and X11 backends still forward the protocol
    // value, which is the span divided by the span at gesture start.
    char const* driver = SDL_GetCurrentVideoDriver();
    m_cumulative = driver && (std::strcmp(driver, "wayland") == 0 ||
                              std::strcmp(driver, "x11") == 0);
  }
  return *m_cumulative;
}

std::optional<PinchRecognizer::Sample>
PinchRecognizer::end_fingers()
{
  if (!m_pinching)
    return std::nullopt;
  m_pinching = false;
  m_latch = m_contacts.size() >= 2;
  Sample sample;
  sample.x = m_x;
  sample.y = m_y;
  sample.active = false;
  return sample;
}

std::optional<PinchRecognizer::Sample>
PinchRecognizer::finger(uint64_t touch, uint64_t id, float x, float y, bool down)
{
  if (!down)
  {
    std::erase_if(m_contacts, [&](Contact const& contact) {
      return contact.touch == touch && contact.id == id;
    });
    if (m_contacts.size() < 2)
      m_latch = false;
    if (m_pinching && (!find(m_touch_a, m_id_a) || !find(m_touch_b, m_id_b)))
      return end_fingers();
    return std::nullopt;
  }

  if (Contact* contact = find(touch, id))
  {
    contact->x = x;
    contact->y = y;
  }
  else
  {
    m_contacts.push_back(Contact{touch, id, x, y});
  }

  if (!m_pinching)
  {
    if (m_latch)
    {
      if (m_contacts.size() < 2)
        m_latch = false;
      return std::nullopt;
    }
    if (m_contacts.size() < 2)
      return std::nullopt;

    auto const& first = m_contacts[m_contacts.size() - 2];
    auto const& second = m_contacts.back();
    m_touch_a = first.touch;
    m_id_a = first.id;
    m_touch_b = second.touch;
    m_id_b = second.id;
    m_x = (first.x + second.x) * 0.5f;
    m_y = (first.y + second.y) * 0.5f;
    m_span = span_of(first.x, first.y, second.x, second.y);
    m_pinching = true;
    // Finger geometry carries the anchor. Drop a platform gesture that
    // started from the same touches so the scale is not applied twice.
    m_platform = false;

    Sample sample;
    sample.scale = 1;
    sample.x = m_x;
    sample.y = m_y;
    return sample;
  }

  Contact const* first = find_locked(m_touch_a, m_id_a);
  Contact const* second = find_locked(m_touch_b, m_id_b);
  if (!first || !second)
    return end_fingers();

  float const cx = (first->x + second->x) * 0.5f;
  float const cy = (first->y + second->y) * 0.5f;
  float const span = span_of(first->x, first->y, second->x, second->y);
  float scale = 1.f;
  if (span >= kMinSpan && m_span >= kMinSpan)
    scale = finite_scale(span / m_span);

  Sample sample;
  sample.scale = scale;
  sample.x = cx;
  sample.y = cy;
  sample.dx = cx - m_x;
  sample.dy = cy - m_y;
  m_x = cx;
  m_y = cy;
  if (span >= kMinSpan)
    m_span = span;
  return sample;
}

std::optional<PinchRecognizer::Sample>
PinchRecognizer::platform_begin(float x, float y)
{
  if (m_pinching)
    return std::nullopt;
  m_platform = true;
  m_platform_scale = 1.f;
  Sample sample;
  sample.x = x;
  sample.y = y;
  return sample;
}

std::optional<PinchRecognizer::Sample>
PinchRecognizer::platform_update(float scale, float x, float y)
{
  if (m_pinching || !m_platform)
    return std::nullopt;

  float factor = scale;
  if (cumulative_scale())
  {
    factor = (m_platform_scale > 0.f && scale > 0.f) ? scale / m_platform_scale : 1.f;
    if (scale > 0.f)
      m_platform_scale = scale;
  }

  Sample sample;
  sample.scale = finite_scale(factor);
  sample.x = x;
  sample.y = y;
  return sample;
}

std::optional<PinchRecognizer::Sample>
PinchRecognizer::platform_end(float x, float y)
{
  if (!m_platform)
    return std::nullopt;
  m_platform = false;
  Sample sample;
  sample.x = x;
  sample.y = y;
  sample.active = false;
  return sample;
}

} // namespace pingus::input
