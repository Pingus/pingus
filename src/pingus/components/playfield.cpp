// Pingus - A free Lemmings clone
// Copyright (C) 1999 Ingo Ruhnke <grumbel@gmail.com>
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

#include "pingus/components/playfield.hpp"

#include <SDL3/SDL_mouse.h>

#include "engine/display/display.hpp"
#include "engine/display/framebuffer.hpp"
#include "engine/gui/gui_manager.hpp"
#include "pingus/globals.hpp"
#include "pingus/pingu.hpp"
#include "pingus/pingu_holder.hpp"
#include "pingus/screens/game_session.hpp"
#include "pingus/screens/playback.hpp"
#include "pingus/server.hpp"
#include "pingus/sound_event.hpp"
#include "pingus/world.hpp"

namespace pingus {

Playfield::Playfield(Server* server_, GameSession* session_, gui::GUIManager const& gui_manager_,
                     Playback const& playback_) :
  gui_manager(gui_manager_),
  server(server_),
  session(session_),
  playback(playback_),
  current_pingu(nullptr),
  mouse_scrolling(false),
  primary_scroll_drag(false),
  mouse_pos_valid(false),
  scroll_speed(),
  scroll_center(),
  scene_context(new SceneContext(Rect())),
  camera(),
  capture_rectangle(session),
  mouse_pos(),
  drag_origin(),
  touch_tap(false),
  pinching(false),
  touch_tap_pos()
{
  camera.set_level(Size(server->get_world()->get_width(), server->get_world()->get_height()));
  resize();
  camera.center_on(server->get_world()->get_start_pos(0));
}

Playfield::~Playfield()
{
}

void
Playfield::draw(DrawingContext& gc)
{
  camera.begin(*scene_context);

  capture_rectangle.set_pingu(current_pingu);
  capture_rectangle.draw(*scene_context);

  server->get_world()->draw(*scene_context);

  if (camera.viewport().size() != Display::get_pixel_size())
    gc.draw_fillrect(Rect(gc.get_rect().size()), Color(0, 0, 0), -10001);
  camera.draw(gc, *scene_context, -10000);
  playback.draw_effect(gc, camera.viewport(), -9999);

  // Draw the scrolling band
  if (mouse_scrolling && !globals::drag_drop_scrolling && !primary_scroll_drag)
  {
    auto& overlay = scene_context->highlight();
    auto const pointer = camera.world_at(mouse_pos);
    auto const center = camera.world_at(scroll_center);
    overlay.draw_line(pointer, center - geom::ioffset(0, 15), Color(0, 255, 0));
    overlay.draw_line(pointer, center + geom::ioffset(0, 15), Color(0, 0, 255));
    overlay.draw_line(pointer, center + geom::ioffset(15, 0), Color(0, 255, 255));
    overlay.draw_line(pointer, center - geom::ioffset(15, 0), Color(255, 255, 0));
    overlay.draw_line(pointer, center, Color(255, 0, 0));
  }
}

Pingu*
Playfield::current_pingu_find(Vector2f const& pos)
{
  float min_dist = 500.0;
  float dist;
  Pingu* c_pingu = nullptr;

  server->get_world()->get_pingus()->for_each([&](Pingu& pingu) {
    if (pingu.is_over(pos.x(), pos.y()))
    {
      dist = pingu.dist(pos.x(), pos.y());

      if (dist < min_dist)
      {
        min_dist = dist;
        c_pingu = &pingu;
      }
    }
  });
  return c_pingu;
}

void
Playfield::update(float delta)
{
  // FIXME: This should be delta dependant
  if (!mouse_scrolling)
  {
    current_pingu = current_pingu_find(Vector2f(camera.world_at(mouse_pos)));
    capture_rectangle.set_pingu(current_pingu);
  }
  else
  {
    // Primary empty-area drag always uses 1:1 drag-drop; RMB may use band style.
    if (globals::drag_drop_scrolling || primary_scroll_drag)
    {
      auto const target = drag_origin + (mouse_pos - scroll_center);
      camera.pan(target - camera.pixel_at({0, 0}));
    }
    else
    {
      scroll((mouse_pos.x() - scroll_center.x()) / 5,
             (mouse_pos.y() - scroll_center.y()) / 5);
    }
  }

  // mouse_pos defaults to (0,0); without a real move that forces continuous
  // scroll to the top-left under fullscreen auto-scroll (common on Android).
  if (globals::auto_scrolling && !mouse_scrolling && !pinching && mouse_pos_valid
      && (Display::is_fullscreen() || Display::has_grab()))
  {
    scroll_speed = static_cast<int>(800 * delta);

    auto const view = camera.viewport();
    if (mouse_pos.x() < view.left() + 10)
      scroll(-scroll_speed, 0);
    else if (mouse_pos.x() > view.right() - 10)
      scroll(scroll_speed, 0);

    if (mouse_pos.y() < view.top() + 10)
      scroll(0, -scroll_speed);
    else if (mouse_pos.y() > view.bottom() - 10)
      scroll(0, scroll_speed);
  }
}

void
Playfield::on_mouse_wheel(float, float y)
{
  if (!mouse_scrolling && !pinching)
    camera.zoom_at(pointer_position(), y);
}

void
Playfield::command_pingu(Vector2i const& pointer)
{
  current_pingu = current_pingu_find(Vector2f(camera.world_at(pointer)));
  if (!current_pingu || !session)
    return;
  bool const assigned = server->send_pingu_action_event(current_pingu, session->get_action_name());
  sound_event(assigned ? "action-assigned" : "action-rejected").play();
}

void
Playfield::resume_touch_scroll()
{
  float x = 0;
  float y = 0;
  if ((SDL_GetMouseState(&x, &y) & SDL_BUTTON_LMASK) == 0)
    return;
  mouse_scrolling = true;
  primary_scroll_drag = true;
  scroll_center = pointer_position();
  drag_origin = camera.pixel_at({0, 0});
  mouse_pos = scroll_center;
  mouse_pos_valid = true;
}

void
Playfield::on_pinch(pingus::input::PinchEvent const& ev)
{
  if (!ev.active)
  {
    pinching = false;
    resume_touch_scroll();
    return;
  }

  // The first finger may already be dragging the level. The pinch owns
  // both the pan and the zoom until it ends.
  pinching = true;
  touch_tap = false;
  if (mouse_scrolling)
    cancel_drag();
  camera.pinch(ev.scale, ev.x, ev.y, ev.dx, ev.dy);
}

void
Playfield::reset_zoom(bool fit)
{
  if (mouse_scrolling || pinching) return;
  if (fit)
    camera.fit();
  else
    camera.reset_zoom();
}

void
Playfield::on_key_pressed(pingus::input::KeyboardEvent const& ev)
{
  if (globals::developer_mode)
  {
    bool spawn = ev.keysym.sym == SDLK_L || ev.keysym.sym == SDLK_R;
    if (spawn)
    {
      Vector2i n = camera.world_at(mouse_pos);
      Vector2f p(static_cast<float>(n.x()), static_cast<float>(n.y()));
      Pingu* pingu = server->get_world()->get_pingus()->create_pingu(p, 0);
      if (pingu)
      {
        Direction d;
        ev.keysym.sym == SDLK_L ? d.left() : d.right();
        pingu->set_direction(d);
      }
    }
  }
}

void
Playfield::on_primary_button_press(int, int)
{
  auto const pointer = pointer_position();

  if (session)
  {
    current_pingu = current_pingu_find(Vector2f(camera.world_at(pointer)));

    if (current_pingu)
    {
      // A mouse click commands immediately. A finger waits until release:
      // the second contact of a pinch would otherwise spend an action.
      if (gui_manager.pointer_from_touch())
      {
        touch_tap = true;
        touch_tap_pos = pointer;
        mouse_pos = pointer;
        mouse_pos_valid = true;
      }
      else
      {
        command_pingu(pointer);
      }
    }
    else
    {
      // Empty area: drag to scroll (touch / no right-button platforms).
      mouse_scrolling = true;
      primary_scroll_drag = true;
      scroll_center = pointer;
      drag_origin = camera.pixel_at({0, 0});
      mouse_pos = pointer;
      mouse_pos_valid = true;
    }
  }
}

void
Playfield::on_primary_button_release(int x, int y)
{
  (void)x;
  (void)y;
  if (touch_tap)
  {
    touch_tap = false;
    auto const pointer = pointer_position();
    auto const delta = pointer - touch_tap_pos;
    if (!pinching && delta.x() * delta.x() + delta.y() * delta.y() <= 16 * 16)
      command_pingu(pointer);
  }
  if (primary_scroll_drag)
    cancel_drag();
}

void
Playfield::on_secondary_button_press(int, int)
{
  mouse_scrolling = true;
  primary_scroll_drag = false;
  scroll_center = pointer_position();

  drag_origin = camera.pixel_at({0, 0});
  mouse_pos = scroll_center;
  mouse_pos_valid = true;
}

void
Playfield::on_secondary_button_release (int /* x */, int /* y */)
{
  cancel_drag();
}

void
Playfield::cancel_drag()
{
  mouse_scrolling = false;
  primary_scroll_drag = false;
}

void
Playfield::on_pointer_move(int, int)
{
  mouse_pos = pointer_position();
  mouse_pos_valid = true;

  if (globals::developer_mode)
  { // Some fun stuff that lets you draw directly on the level
    bool const* keystate = SDL_GetKeyboardState(nullptr);
    if (keystate[SDL_SCANCODE_DELETE])
    {
      CollisionMask mask("other/bash_radius_gfx");
      Vector2i p = camera.world_at(mouse_pos);
      server->get_world()->remove(mask,
                                  p.x() - mask.get_width()/2,
                                  p.y() - mask.get_height()/2);
    }
    else if (keystate[SDL_SCANCODE_INSERT])
    {
      CollisionMask mask("other/bash_radius_gfx");
      Vector2i p = camera.world_at(mouse_pos);
      server->get_world()->put(mask,
                               p.x() - mask.get_width()/2,
                               p.y() - mask.get_height()/2,
                               Groundtype::GP_GROUND);
    }
    else if (keystate[SDL_SCANCODE_HOME])
    {
      CollisionMask mask("other/bash_radius_gfx");
      Vector2i p = camera.world_at(mouse_pos);
      server->get_world()->put(mask,
                               p.x() - mask.get_width()/2,
                               p.y() - mask.get_height()/2,
                               Groundtype::GP_BRIDGE);
    }
  }
}

Vector2i
Playfield::get_pos() const
{
  return camera.center();
}

void
Playfield::set_viewpoint(int x, int y)
{
  camera.center_on({x, y});
}

void
Playfield::scroll (int x, int y)
{
  camera.pan(geom::ioffset(-x, -y));
}

bool
Playfield::is_at(int, int)
{
  return geom::contains(camera.viewport(), pointer_position());
}

Vector2i
Playfield::pointer_position() const
{
  return gui_manager.get_pointer_pixels();
}

void
Playfield::resize()
{
  camera.resize(Rect(Display::get_pixel_size()));
}

} // namespace pingus

/* EOF */
