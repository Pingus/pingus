// Pingus - A free Lemmings clone
// Copyright (C) 2000 Ingo Ruhnke <grumbel@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef HEADER_PINGUS_ENGINE_INPUT_EVENT_HPP
#define HEADER_PINGUS_ENGINE_INPUT_EVENT_HPP

#include <cstring>
#include <string>
#include <vector>

#include <SDL3/SDL_keyboard.h>
#include <SDL3/SDL_events.h>

namespace pingus::input {

enum EventType { BUTTON_EVENT_TYPE,
                 POINTER_EVENT_TYPE,
                 AXIS_EVENT_TYPE,
                 SCROLLER_EVENT_TYPE,
                 KEYBOARD_EVENT_TYPE,
                 TEXT_INPUT_EVENT_TYPE,
                 MOUSE_WHEEL_EVENT_TYPE,
                 PINCH_EVENT_TYPE };

enum ButtonState { BUTTON_RELEASED, BUTTON_PRESSED };

using EventName = int;

struct ButtonEvent
{
  EventName   name;
  ButtonState state;
  /** True when the press came from a touch finger rather than a mouse. */
  bool touch;
};

struct PointerEvent
{
  EventName name;
  float x;
  float y;
};

struct AxisEvent
{
  EventName name;
  float     dir;
};

struct ScrollEvent
{
  EventName name;
  float x_delta;
  float y_delta;
};

struct MouseWheelEvent
{
  float x;
  float y;
};

/** Two-finger pinch. @c scale is the multiplier since the previous sample.
    @c x and @c y are the anchor in framebuffer pixels. @c dx and @c dy move
    the level with the fingers. @c active is false for the sample that ends
    the gesture. */
struct PinchEvent
{
  float scale;
  float x;
  float y;
  float dx;
  float dy;
  bool active;
};

/** The key fields of an SDL_KeyboardEvent (SDL3 has no SDL_Keysym). */
struct Keysym
{
  SDL_Scancode scancode;
  SDL_Keycode sym;
  SDL_Keymod mod;
};

struct KeyboardEvent
{
  bool state;
  Keysym keysym;
};

struct TextInputEvent
{
  /** NUL-terminated UTF-8; SDL3 hands out a pointer that is only valid
      during event processing, so the text is copied (and truncated at a
      character boundary if it does not fit). */
  char text[32];
};

struct Event
{
  EventType type;

  union {
    ButtonEvent button;
    PointerEvent pointer;
    AxisEvent axis;
    ScrollEvent scroll;
    MouseWheelEvent wheel;
    PinchEvent pinch;
    KeyboardEvent keyboard;
    TextInputEvent text;
  };
};

typedef std::vector<Event> EventLst;

inline Event makeButtonEvent(EventName name, ButtonState state, bool touch = false)
{
  Event event;

  event.type  = BUTTON_EVENT_TYPE;
  event.button.name  = name;
  event.button.state = state;
  event.button.touch = touch;

  return event;
}

inline Event makePinchEvent(float scale, float x, float y, float dx, float dy, bool active)
{
  Event event;

  event.type = PINCH_EVENT_TYPE;
  event.pinch.scale = scale;
  event.pinch.x = x;
  event.pinch.y = y;
  event.pinch.dx = dx;
  event.pinch.dy = dy;
  event.pinch.active = active;

  return event;
}

inline Event makePointerEvent(EventName name, float x, float y)
{
  Event event;

  event.type = POINTER_EVENT_TYPE;
  event.pointer.name = name;
  event.pointer.x    = x;
  event.pointer.y    = y;

  return event;
}

inline Event makeAxisEvent(EventName name, float dir)
{
  Event event;

  event.type = AXIS_EVENT_TYPE;
  event.axis.dir  = dir;
  event.axis.name = name;

  return event;
}

inline Event makeScrollerEvent(EventName name, float x_delta, float y_delta)
{
  Event event;

  event.type    = SCROLLER_EVENT_TYPE;
  event.scroll.name    = name;
  event.scroll.x_delta = x_delta;
  event.scroll.y_delta = y_delta;

  return event;
}

inline Event makeMouseWheelEvent(SDL_MouseWheelEvent const& ev)
{
  float const sign = ev.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
  Event event;
  event.type = MOUSE_WHEEL_EVENT_TYPE;
  event.wheel = {sign * ev.x, sign * ev.y};
  return event;
}

inline Event makeKeyboardEvent(SDL_KeyboardEvent const& ev)
{
  Event event;

  event.type = KEYBOARD_EVENT_TYPE;
  event.keyboard.state  = ev.down;
  event.keyboard.keysym = Keysym{ev.scancode, ev.key, ev.mod};

  return event;
}

inline Event makeTextInputEvent(SDL_TextInputEvent const& ev)
{
  Event event;

  event.type = TEXT_INPUT_EVENT_TYPE;
  size_t len = ev.text ? strlen(ev.text) : 0;
  if (len >= sizeof(event.text.text))
  {
    len = sizeof(event.text.text) - 1;
    // do not cut a UTF-8 sequence in half
    while (len > 0 && (static_cast<unsigned char>(ev.text[len]) & 0xC0) == 0x80)
      --len;
  }
  memcpy(event.text.text, ev.text, len);
  event.text.text[len] = '\0';

  return event;
}

} // namespace pingus::input

#endif

/* EOF */
