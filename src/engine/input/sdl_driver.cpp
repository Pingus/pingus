// Pingus - A free Lemmings clone
// Copyright (C) 2007 Ingo Ruhnke <grumbel@gmail.com>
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

#include "engine/input/sdl_driver.hpp"

namespace pingus::input {

SDLDriver::SDLDriver() :
  scroller_bindings(),
  pointer_bindings(),
  keyboard_button_bindings(),
  mouse_button_bindings(),
  joystick_button_bindings(),
  joystick_axis_bindings(),
  keyboard_binding(nullptr),
  joystick_handles()
{
  // Scancode name dump removed: under --debug it spammed hundreds of
  // "Key: '...'" lines at startup with no user-facing value.
}

SDLDriver::~SDLDriver()
{

}

std::unique_ptr<Keyboard>
SDLDriver::create_keyboard(prio::ReaderObject const& /* reader_object */, Control* parent)
{
  auto keyboard = std::make_unique<Keyboard>(parent);
  keyboard_binding = keyboard.get();
  return keyboard;
}

std::unique_ptr<Button>
SDLDriver::create_button(prio::ReaderObject const& reader_object, Control* parent)
{
  //log_info("SDL: " << reader_object.get_name());
  if (reader_object.get_name() == "sdl:joystick-button")
  {
    prio::ReaderMapping reader = reader_object.get_mapping();
    JoystickButtonBinding binding;

    binding.device = 0;
    binding.button = 0;
    reader.read("device", binding.device);
    reader.read("button", binding.button);

    binding.instance = open_joystick(binding.device);
    if (binding.instance)
    {
      auto button = std::make_unique<Button>(parent);
      binding.binding = button.get();
      joystick_button_bindings.push_back(binding);

      return button;
    }
    else
    {
      return {};
    }
  }
  else if (reader_object.get_name() == "sdl:mouse-button")
  {
    prio::ReaderMapping reader = reader_object.get_mapping();
    auto button = std::make_unique<Button>(parent);

    MouseButtonBinding binding;
    reader.read("button", binding.button);
    binding.binding = button.get();
    mouse_button_bindings.push_back(binding);

    return button;
  }
  else if (reader_object.get_name() == "sdl:keyboard-button")
  {
    prio::ReaderMapping reader = reader_object.get_mapping();

    std::string key_str;
    if (reader.read("key", key_str))
    {
      SDL_Keycode key = SDL_GetKeyFromName(key_str.c_str());
      if (key != SDLK_UNKNOWN)
      {
        auto button = std::make_unique<Button>(parent);

        KeyboardButtonBinding binding;
        binding.key = key;
        binding.binding = button.get();
        keyboard_button_bindings.push_back(binding);

        return button;
      }
      else
      {
        log_error("couldn't find keycode for key '{}'", key_str);
        return nullptr;
      }
    }
    else
    {
      log_error("'key' missing");
      return nullptr;
    }
  }
  else
  {
    return nullptr;
  }
}

std::unique_ptr<Axis>
SDLDriver::create_axis(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() == "sdl:joystick-axis")
  {
    prio::ReaderMapping reader = reader_object.get_mapping();

    JoystickAxisBinding binding;

    binding.device = 0;
    binding.axis = 0;
    reader.read("device", binding.device);
    reader.read("axis",   binding.axis);

    binding.instance = open_joystick(binding.device);
    if (binding.instance)
    {
      auto axis = std::make_unique<Axis>(parent);

      binding.binding = axis.get();
      joystick_axis_bindings.push_back(binding);

      return axis;
    }
    else
    {
      return {};
    }
  }
  else
  {
    return {};
  }
}

std::unique_ptr<Scroller>
SDLDriver::create_scroller(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() == "sdl:mouse-scroller")
  {
    auto scroller = std::make_unique<Scroller>(parent);

    ScrollerBinding binding;
    binding.binding = scroller.get();
    scroller_bindings.push_back(binding);

    return scroller;
  }
  else
  {
    return {};
  }
}

std::unique_ptr<Pointer>
SDLDriver::create_pointer(prio::ReaderObject const& reader_object, Control* parent)
{
  if (reader_object.get_name() == "sdl:mouse-pointer")
  {
    auto pointer = std::make_unique<Pointer>(parent);

    PointerBinding binding;
    binding.binding = pointer.get();
    pointer_bindings.push_back(binding);

    return pointer;
  }
  else
  {
    return {};
  }
}

SDL_JoystickID
SDLDriver::open_joystick(int device)
{
  auto i = joystick_handles.find(device);
  if (i != joystick_handles.end())
  {
    return SDL_GetJoystickID(i->second);
  }

  int count = 0;
  SDL_JoystickID* ids = SDL_GetJoysticks(&count);
  SDL_JoystickID id = 0;
  if (ids && device >= 0 && device < count)
  {
    id = ids[device];
  }
  SDL_free(ids);

  if (!id)
  {
    log_error("couldn't find joystick number {} ({} connected)", device, count);
    return 0;
  }

  SDL_Joystick* joy = SDL_OpenJoystick(id);
  if (!joy)
  {
    log_error("couldn't open joystick number {}: {}", device, SDL_GetError());
    return 0;
  }

  log_info("opened joystick number {}: '{}'", device, SDL_GetJoystickName(joy));
  joystick_handles[device] = joy;
  return id;
}

void
SDLDriver::update(float /* delta */)
{
}

void
SDLDriver::dispatch_event(SDL_Event const& event)
{
  switch(event.type)
  {
    case SDL_EVENT_MOUSE_MOTION:
    {
      float const density = SDL_GetWindowPixelDensity(SDL_GetWindowFromID(event.motion.windowID));
      for (auto const& pointer : pointer_bindings)
        pointer.binding->set_pos(geom::fpoint(event.motion.x * density, event.motion.y * density));

      for(auto i = scroller_bindings.begin();
          i != scroller_bindings.end(); ++i)
      {
        i->binding->set_delta(geom::fpoint(event.motion.xrel * density, event.motion.yrel * density));
      }
      break;
    }

    case SDL_EVENT_MOUSE_WHEEL:
      log_error("mousewheel not implemented: {} {} {}", event.wheel.which, event.wheel.x, event.wheel.y);
      break;

    case SDL_EVENT_TEXT_INPUT:
      if (keyboard_binding)
      {
        keyboard_binding->send_event(event);
      }
      break;

    case SDL_EVENT_TEXT_EDITING:
      log_error("textediting not implemented: {} {} '{}'",
                event.edit.start, event.edit.length,
                event.edit.text ? event.edit.text : "");
      break;

    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
      for(auto i = mouse_button_bindings.begin();
          i != mouse_button_bindings.end(); ++i)
      {
        if (event.button.button == (*i).button)
        {
          if (event.button.down)
            (*i).binding->set_state(BUTTON_PRESSED);
          else
            (*i).binding->set_state(BUTTON_RELEASED);
        }
      }
      break;


    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
      // keyboard events
      if (keyboard_binding)
        keyboard_binding->send_event(event);

      // game button events
      for(auto i = keyboard_button_bindings.begin();
          i != keyboard_button_bindings.end(); ++i)
      {
        if (event.key.key == i->key)
        {
          if (event.key.down)
            i->binding->set_state(BUTTON_PRESSED);
          else
            i->binding->set_state(BUTTON_RELEASED);
        }
      }
      break;

    case SDL_EVENT_JOYSTICK_AXIS_MOTION:
      for(auto i = joystick_axis_bindings.begin();
          i != joystick_axis_bindings.end(); ++i)
      {
        if (event.jaxis.which == i->instance &&
            event.jaxis.axis  == i->axis)
          i->binding->set_state(static_cast<float>(event.jaxis.value) / 32767.0f);
      }
      break;

    case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
    case SDL_EVENT_JOYSTICK_BUTTON_UP:
      for(auto i = joystick_button_bindings.begin();
          i != joystick_button_bindings.end(); ++i)
      {
        if (event.jbutton.which  == i->instance &&
            event.jbutton.button == i->button)
        {
          i->binding->set_state(event.jbutton.down ? BUTTON_PRESSED : BUTTON_RELEASED);
        }
      }
      break;

    default:
      // FIXME: Do something with other events
      break;
  }
}

} // namespace pingus::input

/* EOF */
