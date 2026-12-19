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

#include "engine/screen/screen_manager.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iostream>
#include <optional>
#include <utility>

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_version.h>
#include <SDL3/SDL_video.h>

#include <logmich/log.hpp>

#include <geom/point.hpp>

#include "engine/display/display.hpp"
#include "engine/display/drawing_context.hpp"
#include "engine/display/framebuffer.hpp"
#include "engine/input/driver_factory.hpp"
#include "engine/input/manager.hpp"
#include "engine/screen/screen.hpp"
#include "engine/sound/sound.hpp"
#include "pingus/event_name.hpp"
#include "pingus/fonts.hpp"
#include "pingus/fps_counter.hpp"
#include "pingus/global_event.hpp"
#include "pingus/globals.hpp"

#ifdef __EMSCRIPTEN__
#  include <emscripten.h>
#endif

namespace pingus {

namespace {

template<class C>
void write(std::ostream& out, C const& value)
{
  out.write(reinterpret_cast<char const*>(&value), sizeof(value));
}

template<class C>
void read(std::istream& out, C& value)
{
  out.read(reinterpret_cast<char*>(&value), sizeof(value));
}

void write_events(std::ostream& out, std::vector<pingus::input::Event> const& events)
{
  write(out, events.size());
  for(std::vector<pingus::input::Event>::const_iterator i = events.begin();
      i != events.end();
      ++i)
  {
    write(out, *i);
  }
}

geom::fpoint
touch_pixels(SDL_TouchFingerEvent const& finger)
{
  int width = 0;
  int height = 0;
  if (SDL_Window* window = SDL_GetWindowFromID(finger.windowID))
    SDL_GetWindowSizeInPixels(window, &width, &height);
  if (width <= 0 || height <= 0)
  {
    auto const size = Display::get_pixel_size();
    width = std::max(1, size.width());
    height = std::max(1, size.height());
  }
  return {finger.x * static_cast<float>(width), finger.y * static_cast<float>(height)};
}

geom::fpoint
pointer_pixels()
{
  float x = 0;
  float y = 0;
  SDL_GetMouseState(&x, &y);
  SDL_Window* window = SDL_GetMouseFocus();
  float const density = window ? SDL_GetWindowPixelDensity(window) : 1.f;
  return {x * density, y * density};
}

void
emit_pinch(pingus::input::Controller& controller, pingus::input::PinchRecognizer::Sample const& sample)
{
  controller.add_pinch_event(sample.scale, sample.x, sample.y, sample.dx, sample.dy, sample.active);
}

void read_events(std::istream& out, std::vector<pingus::input::Event>& events)
{
  std::vector<pingus::input::Event>::size_type len;
  read(out, len);
  for(std::vector<pingus::input::Event>::size_type i = 0; i < len; ++i)
  {
    pingus::input::Event event;
    read(out, event);
    events.push_back(event);
  }
}

} // namespace

ScreenManager* ScreenManager::instance_ = nullptr;

ScreenManager::ScreenManager(pingus::input::Manager& arg_input_manager,
                             pingus::input::ControllerPtr arg_input_controller) :
  input_manager(arg_input_manager),
  input_controller(std::move(arg_input_controller)),
  display_gc(new DrawingContext()),
  fps_counter(),
  cursor(),
  screens(Display::get_size()),
  presented(),
  transition(),
  mouse_pos(),
  record_input(false),
  playback_input(false),
  last_ticks(0)
{
  assert(instance_ == nullptr);
  instance_ = this;

  cursor = Sprite("core/cursors/animcross");
  fps_counter = std::unique_ptr<FPSCounter>(new FPSCounter());
  if (!SDL_AddEventWatch(watch_lifecycle, this))
    log_warn("Cannot watch application lifecycle: {}", SDL_GetError());
}

ScreenManager::~ScreenManager()
{
  SDL_RemoveEventWatch(watch_lifecycle, this);
  instance_ = nullptr;
}

void
ScreenManager::display()
{
  show_software_cursor(globals::software_cursor);
  last_ticks = SDL_GetTicks();
  last_activity = last_ticks;

#ifdef __EMSCRIPTEN__
  std::fprintf(stderr,
    "[pingus] ScreenManager::display: screens=%zu last_ticks=%llu — registering main loop\n",
    screens.size(), static_cast<unsigned long long>(last_ticks));
  // Browser-driven loop via requestAnimationFrame (fps=0). Avoids SDL_Delay
  // busy-waits that spin the tab at 100% CPU without ASYNCIFY.
  // simulate_infinite_loop=false: return to caller so we do not JS-throw/unwind
  // the C stack (that would run destructors for stack-allocated game state).
  // Application / managers are heap-allocated on Emscripten for this reason.
  emscripten_set_main_loop_arg(&ScreenManager::emscripten_main_loop, this, 0, false);
  std::fprintf(stderr, "[pingus] ScreenManager::display: main loop registered, returning to JS\n");
#else
  while (!screens.empty())
  {
    run_one_frame();
  }
#endif
}

#ifdef __EMSCRIPTEN__
void
ScreenManager::emscripten_main_loop(void* arg)
{
  ScreenManager* self = static_cast<ScreenManager*>(arg);
  if (self->screens.empty())
  {
    std::fprintf(stderr, "[pingus] main loop: screen stack empty — cancelling\n");
    emscripten_cancel_main_loop();
    return;
  }
  self->run_one_frame();
}
#endif

void
ScreenManager::run_one_frame()
{
  float const interval = 1.f / std::max(1.f, globals::desired_fps);
  float previous_frame_time;
  std::vector<pingus::input::Event> events;

  // Get time and update pingus::input::Events
  if (playback_input)
  {
    // Get Time
    read(std::cin, previous_frame_time);

    // Update InputManager so that SDL_QUIT and stuff can be
    // handled, even if the basic events are taken from record
    input_manager.update(previous_frame_time);
    input_controller->clear_events();
    read_events(std::cin, events);
  }
  else
  {
    bool woke_on_input = false;
#ifndef __EMSCRIPTEN__
    if (presented && !transition.active() && !globals::print_fps &&
        last_ticks - last_activity >= 750)
    {
      int const idle = presented->idle_interval_ms();
      auto const elapsed = SDL_GetTicks() - last_ticks;
      if (idle > 0 && elapsed < static_cast<Uint64>(idle))
      {
        // A null event leaves it queued for process_events(). Waiting
        // here includes the time already spent drawing and pacing.
        woke_on_input = SDL_WaitEventTimeout(nullptr, idle - static_cast<int>(elapsed));
      }
    }
#endif
    Uint64 const ticks = SDL_GetTicks();
    previous_frame_time = static_cast<float>(ticks - last_ticks) / 1000.f;
    last_ticks = ticks;
    // Unpausing must not run a backlog of ticks from the idle wait.
    if (woke_on_input)
      previous_frame_time = std::min(previous_frame_time, interval);

    // Update InputManager and get Events
    process_events();
    input_manager.update(previous_frame_time);
    input_controller->poll_events(events);
    if (!events.empty() || transition.active() || woke_on_input)
      last_activity = ticks;
  }

  if (record_input)
  {
    write(std::cerr, previous_frame_time);
    write_events(std::cerr, events);
  }

  if (globals::software_cursor)
    cursor.update(previous_frame_time);

  // Loading and app suspension can take seconds. Do not lose input or
  // advance the simulation by the entire stall on the first frame back.
  update(previous_frame_time > 1.f ? interval : previous_frame_time, events);

#ifndef __EMSCRIPTEN__
  // requestAnimationFrame already paces the browser loop.
  auto const elapsed = static_cast<float>(SDL_GetTicks() - last_ticks) / 1000.f;
  if (elapsed < interval)
    SDL_Delay(static_cast<Uint32>(1000.f * (interval - elapsed)));
#endif
}

void
ScreenManager::update(float delta, std::vector<pingus::input::Event> const& events)
{
  sound::PingusSound::update(delta);
  for (auto const& event : events)
    if (event.type == input::POINTER_EVENT_TYPE && event.pointer.name == STANDARD_POINTER)
      mouse_pos = Vector2i(static_cast<int>(event.pointer.x), static_cast<int>(event.pointer.y));

  // Poll the OS and move the cursor throughout the transition, but keep
  // both simulations still and discard clicks intended for the old view.
  if (transition.active())
  {
    transition.advance(delta);
    if (!transition.active())
      input_manager.refresh();
  }
  else if (!presented || presented == screens.current())
  {
    screens.update(delta, events);
  }

  auto const current = screens.current();
  if (!current) return;
  if (presented && presented != current)
  {
    presented->draw(*display_gc);
    transition.start(Display::get_framebuffer()->capture_layer(*display_gc), next_effect);
    display_gc->clear();
    if (!transition.active())
      input_manager.refresh();
  }
  presented = current;
  draw_frame();
}

void
ScreenManager::draw_frame()
{
  presented->draw(*display_gc);

  // Render the DrawingContext to the screen
  display_gc->render(*Display::get_framebuffer(), geom::irect(geom::ipoint(0,0), Size(Display::get_width(),
                                                                           Display::get_height())));
  display_gc->clear();
  transition.draw();

  // Draw the mouse pointer
  if (globals::software_cursor)
  {
    auto const pos = Display::get_ui_scale().to_logical(mouse_pos);
    cursor.render(pos.x(), pos.y(), *Display::get_framebuffer());
  }

  // Draw FPS Counter
  if (globals::print_fps)
  {
    fps_counter->draw();
    if (globals::developer_mode)
    {
      pingus::fonts::pingus_small.render(geom::origin::CENTER, Display::get_width()/2, 60,
                                 "Developer Mode", *Display::get_framebuffer());
    }
  }
  else if (globals::developer_mode)
  {
    pingus::fonts::pingus_small.render(geom::origin::CENTER, Display::get_width()/2, 35,
                               "Developer Mode", *Display::get_framebuffer());
  }

  Display::flip_display();
}

bool SDLCALL
ScreenManager::watch_lifecycle(void* userdata, SDL_Event* event)
{
  if (event->type == SDL_EVENT_WILL_ENTER_BACKGROUND || event->type == SDL_EVENT_TERMINATING)
  {
    auto& self = *static_cast<ScreenManager*>(userdata);
    // Mobile platforms may suspend before the next poll. SDL can also
    // invoke watches on another thread, which must never touch the world.
    if (SDL_IsMainThread())
      self.screens.checkpoint();
    else
      self.checkpoint_pending = true;
  }
  return true;
}

void
ScreenManager::process_events()
{
  input::SDLDriverFactory& driver_factory = dynamic_cast<input::SDLDriverFactory&>(input_manager.driver_factory());
  SDL_Event event;
  while (SDL_PollEvent(&event))
  {
    switch (event.type) {
      case SDL_EVENT_QUIT:
        screens.checkpoint();
        pop_all_screens();
        break;

      case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        Display::sync_window_size();
        break;

      case SDL_EVENT_MOUSE_WHEEL:
        // Wheel ticks are independent of the configured playfield scroller.
        input_controller->add_mouse_wheel_event(event.wheel);
        break;

      case SDL_EVENT_FINGER_DOWN:
      case SDL_EVENT_FINGER_UP:
      case SDL_EVENT_FINGER_MOTION:
      case SDL_EVENT_FINGER_CANCELED:
      {
        auto const pixels = touch_pixels(event.tfinger);
        bool const down = event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION;
        if (auto const sample = pinch.finger(event.tfinger.touchID, event.tfinger.fingerID,
                                              pixels.x(), pixels.y(), down))
          emit_pinch(*input_controller, *sample);
        break;
      }

#if SDL_VERSION_ATLEAST(3, 4, 0)
      case SDL_EVENT_PINCH_BEGIN:
      case SDL_EVENT_PINCH_UPDATE:
      case SDL_EVENT_PINCH_END:
      {
        auto const anchor = pointer_pixels();
        std::optional<pingus::input::PinchRecognizer::Sample> sample;
        if (event.type == SDL_EVENT_PINCH_BEGIN)
          sample = pinch.platform_begin(anchor.x(), anchor.y());
        else if (event.type == SDL_EVENT_PINCH_UPDATE)
          sample = pinch.platform_update(event.pinch.scale, anchor.x(), anchor.y());
        else
          sample = pinch.platform_end(anchor.x(), anchor.y());
        if (sample)
          emit_pinch(*input_controller, *sample);
        break;
      }
#endif

      case SDL_EVENT_MOUSE_MOTION:
      case SDL_EVENT_TEXT_INPUT:
      case SDL_EVENT_TEXT_EDITING:
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
      case SDL_EVENT_MOUSE_BUTTON_UP:
      case SDL_EVENT_KEY_DOWN:
      case SDL_EVENT_KEY_UP:
      case SDL_EVENT_JOYSTICK_AXIS_MOTION:
      case SDL_EVENT_JOYSTICK_BUTTON_DOWN:
      case SDL_EVENT_JOYSTICK_BUTTON_UP:
        if (event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_KEY_DOWN) {
          // Preserve raw editing keys without also activating a mapped
          // game control. Always deliver releases to clear held controls.
          auto const screen = screens.current();
          if (event.key.down && screen && screen->wants_text_input() &&
              event.key.key != SDLK_ESCAPE && event.key.key != SDLK_AC_BACK &&
              !(event.key.key >= SDLK_F1 && event.key.key <= SDLK_F12))
          {
            input_controller->add_keyboard_event(event.key);
            break;
          }
          if (event.key.down) {
            global_event.on_button_press(event.key);
          } else {
            global_event.on_button_release(event.key);
          }
        }

        driver_factory.dispatch_event(event);
        break;

      default:
        log_debug("unknown SDL_Event type: {}", static_cast<Uint32>(event.type));
        break;
    }
  }
  if (checkpoint_pending.exchange(false))
    screens.checkpoint();
}

ScreenPtr
ScreenManager::get_current_screen()
{
  return screens.current();
}

ScreenManager*
ScreenManager::instance()
{
  return instance_;
}

void
ScreenManager::push_screen(ScreenPtr const& screen)
{
  next_effect = FrameLayer::Effect::Fade;
  screens.push(screen);
}

void
ScreenManager::pop_screen()
{
  next_effect = FrameLayer::Effect::Fade;
  screens.pop();
}

void
ScreenManager::pop_all_screens()
{
  transition.cancel();
  screens.clear();
  presented.reset();
}

void
ScreenManager::replace_screen(ScreenPtr screen, bool animate)
{
  if (!animate)
  {
    transition.cancel();
    presented.reset();
  }
  next_effect = FrameLayer::Effect::Erase;
  screens.replace(std::move(screen));
}

void
ScreenManager::resize(Size const& size)
{
  // An old layer has the previous drawable dimensions and UI scale.
  transition.cancel();
  presented.reset();
  display_gc->set_rect(geom::irect(size));
  screens.resize(size);
  input_manager.refresh();
}

void
ScreenManager::show_software_cursor(bool visible)
{
  globals::software_cursor = visible;

  if (globals::software_cursor)
  {
    SDL_HideCursor();
  }
  else
  {
    SDL_ShowCursor();
  }
}

} // namespace pingus

/* EOF */
