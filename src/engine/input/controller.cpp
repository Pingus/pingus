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

#include "engine/input/control.hpp"

#include "engine/input/controller_description.hpp"

namespace pingus::input {

Controller::Controller(ControllerDescription const& desc) :
  buttons(),
  axes(),
  pointers(),
  scrollers(),
  keyboards(),
  events()
{
  std::vector<int> const& button_lst = desc.get_buttons();
  for(auto i = button_lst.begin(); i != button_lst.end(); ++i)
  {
    add_button(*i, std::make_unique<ControllerButton>(this, *i));
  }

  std::vector<int> const& axis_lst = desc.get_axes();
  for(auto i = axis_lst.begin(); i != axis_lst.end(); ++i)
  {
    add_axis(*i, std::make_unique<ControllerAxis>(this, *i));
  }

  std::vector<int> const& pointer_lst = desc.get_pointers();
  for(auto i = pointer_lst.begin(); i != pointer_lst.end(); ++i)
  {
    add_pointer(*i, std::make_unique<ControllerPointer>(this, *i));
  }

  std::vector<int> const& scroller_lst = desc.get_scrollers();
  for(auto i = scroller_lst.begin(); i != scroller_lst.end(); ++i)
  {
    add_scroller(*i, std::make_unique<ControllerScroller>(this, *i));
  }

  std::vector<int> const& keyboard_lst = desc.get_keyboards();
  for(auto i = keyboard_lst.begin(); i != keyboard_lst.end(); ++i)
  {
    add_keyboard(*i, std::make_unique<ControllerKeyboard>(this, *i));
  }
}

Controller::~Controller()
{
}

ControllerScroller*
Controller::get_scroller(int id)
{
  if (id >= 0 && id < int(scrollers.size()))
    return scrollers[static_cast<size_t>(id)].get();
  else
    return nullptr;
}

void
Controller::add_scroller(int id, std::unique_ptr<ControllerScroller> scroller)
{
  if (int(scrollers.size())-1 < id)
    scrollers.resize(id+1);

  assert(scrollers[id] == nullptr);
  scrollers[id] = std::move(scroller);
}

ControllerPointer*
Controller::get_pointer(int id)
{
  if (id >= 0 && id < int(pointers.size()))
    return pointers[id].get();
  else
    return nullptr;
}

ControllerKeyboard*
Controller::get_keyboard(int id)
{
  if (id >= 0 && id < int(keyboards.size()))
    return keyboards[id].get();
  else
    return nullptr;
}

void
Controller::add_keyboard(int id, std::unique_ptr<ControllerKeyboard> keyboard)
{
  if (int(keyboards.size())-1 < id)
    keyboards.resize(id+1);

  assert(keyboards[id] == nullptr);
  keyboards[id] = std::move(keyboard);
}

void
Controller::add_pointer(int id, std::unique_ptr<ControllerPointer> pointer)
{
  if (int(pointers.size())-1 < id)
    pointers.resize(id+1);

  assert(pointers[id] == nullptr);
  pointers[id] = std::move(pointer);
}

ControllerAxis*
Controller::get_axis(int id)
{
  assert(id >= 0 && id < int(axes.size()));
  return axes[id].get();
}

void
Controller::add_axis(int id, std::unique_ptr<ControllerAxis> axis)
{
  if (int(axes.size())-1 < id)
    axes.resize(id + 1);

  assert(axes[id] == nullptr);
  axes[id] = std::move(axis);
}

ControllerButton*
Controller::get_button(int id)
{
  assert(id >= 0 && id < int(buttons.size()));
  return buttons[id].get();
}

void
Controller::refresh()
{
  for(auto i = axes.begin(); i != axes.end(); ++i)
  {
    if (*i)
    {
      add_axis_event(static_cast<int>(i - axes.begin()), (*i)->get_pos());
    }
  }

  for(auto i = pointers.begin(); i != pointers.end(); ++i)
  {
    if (*i)
    {
      add_pointer_event(static_cast<int>(i - pointers.begin()), (*i)->get_pos().x(), (*i)->get_pos().y());
    }
  }

  // FIXME: not handling buttons, as their state might be out of date (i.e. still pressed)

  // not handling scrollers, as they don't really have state
}

void
Controller::update(float delta)
{
  for(auto i = buttons.begin(); i != buttons.end(); ++i)
    if (*i) (*i)->update(delta);

  for(auto i = axes.begin(); i != axes.end(); ++i)
    if (*i) (*i)->update(delta);

  for(auto i = pointers.begin(); i != pointers.end(); ++i)
    if (*i) (*i)->update(delta);

  for(auto i = scrollers.begin(); i != scrollers.end(); ++i)
    if (*i) (*i)->update(delta);
}

void
Controller::add_button(int id, std::unique_ptr<ControllerButton> button)
{
  if (int(buttons.size())-1 < id)
    buttons.resize(id+1);

  assert(buttons[id] == nullptr);
  buttons[id] = std::move(button);
}

void
Controller::add_axis_event(int id, float pos)
{
  events.push_back(makeAxisEvent(id, pos));
}

void
Controller::add_button_event(int id, ButtonState state, bool touch)
{
  events.push_back(makeButtonEvent(id, state, touch));
}

void
Controller::add_pointer_event(int id, float x, float y)
{
  events.push_back(makePointerEvent(id, x, y));
}

void
Controller::add_scroller_event(int id, float xrel, float yrel)
{
  // Button and axis scrollers are sampled every frame. A zero delta
  // has no effect and would keep an otherwise idle screen awake.
  if (xrel != 0.f || yrel != 0.f)
    events.push_back(makeScrollerEvent(static_cast<EventName>(id), xrel, yrel));
}

void
Controller::add_mouse_wheel_event(SDL_MouseWheelEvent const& ev)
{
  events.push_back(makeMouseWheelEvent(ev));
}

void
Controller::add_pinch_event(float scale, float x, float y, float dx, float dy, bool active)
{
  events.push_back(makePinchEvent(scale, x, y, dx, dy, active));
}

void
Controller::add_keyboard_event(SDL_KeyboardEvent const& ev)
{
  events.push_back(makeKeyboardEvent(ev));
}

void
Controller::add_text_input_event(SDL_TextInputEvent const& ev)
{
  events.push_back(makeTextInputEvent(ev));
}

void
Controller::clear_events()
{
  events.clear();
}

void
Controller::poll_events(std::vector<Event>& out_events)
{
  for(std::vector<Event>::iterator i = events.begin(); i != events.end(); ++i)
    out_events.push_back(*i);

  events.clear();
}

} // namespace pingus::input

/* EOF */
