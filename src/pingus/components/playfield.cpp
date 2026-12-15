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

#include "engine/display/display.hpp"
#include "engine/display/framebuffer.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/sound/sound.hpp"
#include "pingus/globals.hpp"
#include "pingus/pingu.hpp"
#include "pingus/pingu_holder.hpp"
#include "pingus/screens/game_session.hpp"
#include "pingus/server.hpp"
#include "pingus/world.hpp"

namespace pingus {

namespace {

// The level and the selection rectangle share a native-pixel viewport.
// Keep the surrounding UI clip stack (including screen transitions) intact.
class PlayfieldDrawingRequest final : public DrawingRequest
{
public:
  explicit PlayfieldDrawingRequest(SceneContext& scene) :
    DrawingRequest(Vector2i(0, 0), -10000), m_scene(scene)
  {}

  void render(Framebuffer& fb, Rect const&) override
  {
    struct RestoreScale
    {
      Framebuffer& target;
      UIScale scale;
      ~RestoreScale() { target.set_scale(scale); }
    } restore{fb, fb.scale()};

    fb.set_scale(UIScale());
    m_scene.render(fb, Rect(fb.get_size()));
  }

private:
  SceneContext& m_scene;
};

} // namespace

Playfield::Playfield(Server* server_, GameSession* session_, gui::GUIManager const& gui_manager_) :
  gui_manager(gui_manager_),
  viewport(),
  server(server_),
  session(session_),
  current_pingu(nullptr),
  mouse_scrolling(false),
  primary_scroll_drag(false),
  mouse_pos_valid(false),
  scroll_speed(),
  scroll_center(),
  scene_context(new SceneContext(viewport)),
  state(0, 0),
  capture_rectangle(session),
  clipping_rectangles(),
  mouse_pos(),
  old_state_pos()
{
  state.set_limit(Rect(geom::ipoint(0, 0),
                       Size(server->get_world()->get_width(),
                            server->get_world()->get_height())));

  resize();

  // FIXME: Temporary workaround till start-pos is integrated a bit more properly
  state.set_pos(server->get_world()->get_start_pos(0));
}

Playfield::~Playfield()
{
}

void
Playfield::draw(DrawingContext& gc)
{
  scene_context->clear();

  state.push(*scene_context);

  capture_rectangle.set_pingu(current_pingu);
  capture_rectangle.draw(*scene_context);

  server->get_world()->draw(*scene_context);

  state.pop(*scene_context);

  if (viewport.size() != Display::get_pixel_size())
    gc.draw_fillrect(Rect(gc.get_rect().size()), Color(0, 0, 0), -10001);
  gc.draw(new PlayfieldDrawingRequest(*scene_context));

  // Draw the scrolling band
  if (mouse_scrolling && !globals::drag_drop_scrolling && !primary_scroll_drag)
  {
    auto& overlay = scene_context->highlight();
    overlay.draw_line(mouse_pos, scroll_center - geom::ioffset(0, 15), Color(0, 255, 0));
    overlay.draw_line(mouse_pos, scroll_center + geom::ioffset(0, 15), Color(0, 0, 255));
    overlay.draw_line(mouse_pos, scroll_center + geom::ioffset(15, 0), Color(0, 255, 255));
    overlay.draw_line(mouse_pos, scroll_center - geom::ioffset(15, 0), Color(255, 255, 0));
    overlay.draw_line(mouse_pos, scroll_center, Color(255, 0, 0));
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
    current_pingu = current_pingu_find(Vector2f(state.screen2world(mouse_pos)));
    capture_rectangle.set_pingu(current_pingu);
  }
  else
  {
    // Primary empty-area drag always uses 1:1 drag-drop; RMB may use band style.
    if (globals::drag_drop_scrolling || primary_scroll_drag)
    {
      state.set_pos(old_state_pos.as_vec() + (scroll_center.as_vec() - mouse_pos.as_vec()));
    }
    else
    {
      state.set_pos(Vector2i(state.get_pos().x() - static_cast<int>(static_cast<float>(scroll_center.x() - mouse_pos.x()) * 0.2f),
                             state.get_pos().y() - static_cast<int>(static_cast<float>(scroll_center.y() - mouse_pos.y()) * 0.2f)));
    }
  }

  // mouse_pos defaults to (0,0); without a real move that forces continuous
  // scroll to the top-left under fullscreen auto-scroll (common on Android).
  if (globals::auto_scrolling && mouse_pos_valid
      && (Display::is_fullscreen() || Display::has_grab()))
  {
    scroll_speed = static_cast<int>(800 * delta);

    if (mouse_pos.x() < 10)
    {
      state.set_pos(state.get_pos() - geom::ioffset(scroll_speed, 0));
    }
    else if (mouse_pos.x() > viewport.width() - 10)
    {
      state.set_pos(state.get_pos() + geom::ioffset(scroll_speed, 0));
    }

    if (mouse_pos.y() < 10)
    {
      state.set_pos(state.get_pos() - geom::ioffset(0, scroll_speed));
    }
    else if (mouse_pos.y() > viewport.height() - 10)
    {
      state.set_pos(state.get_pos() + geom::ioffset(0, scroll_speed));
    }
  }
}

void
Playfield::on_key_pressed(pingus::input::KeyboardEvent const& ev)
{
  if (globals::developer_mode)
  {
    bool spawn = ev.keysym.sym == SDLK_L || ev.keysym.sym == SDLK_R;
    if (spawn)
    {
      Vector2i n = state.screen2world(mouse_pos);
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
    current_pingu = current_pingu_find(Vector2f(state.screen2world(pointer)));

    if (current_pingu)
    {
      bool const assigned = server->send_pingu_action_event(current_pingu, session->get_action_name());
      sound::PingusSound::play_sound(assigned ? "plop2" : "chink", 0.35f);
    }
    else
    {
      // Empty area: drag to scroll (touch / no right-button platforms).
      mouse_scrolling = true;
      primary_scroll_drag = true;
      scroll_center = pointer;
      old_state_pos = state.get_pos();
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
  if (primary_scroll_drag)
  {
    mouse_scrolling = false;
    primary_scroll_drag = false;
  }
}

void
Playfield::on_secondary_button_press(int, int)
{
  mouse_scrolling = true;
  primary_scroll_drag = false;
  scroll_center = pointer_position();

  old_state_pos = state.get_pos();
  mouse_pos = scroll_center;
  mouse_pos_valid = true;
}

void
Playfield::on_secondary_button_release (int /* x */, int /* y */)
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
      Vector2i p = state.screen2world(mouse_pos);
      server->get_world()->remove(mask,
                                  p.x() - mask.get_width()/2,
                                  p.y() - mask.get_height()/2);
    }
    else if (keystate[SDL_SCANCODE_INSERT])
    {
      CollisionMask mask("other/bash_radius_gfx");
      Vector2i p = state.screen2world(mouse_pos);
      server->get_world()->put(mask,
                               p.x() - mask.get_width()/2,
                               p.y() - mask.get_height()/2,
                               Groundtype::GP_GROUND);
    }
    else if (keystate[SDL_SCANCODE_HOME])
    {
      CollisionMask mask("other/bash_radius_gfx");
      Vector2i p = state.screen2world(mouse_pos);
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
  return Vector2i(state.get_pos().x(),
                  state.get_pos().y());
}

void
Playfield::set_viewpoint(int x, int y)
{
  state.set_pos(Vector2i(x, y));
}

void
Playfield::scroll (int x, int y)
{
  state.set_pos(state.get_pos() + geom::ioffset(x, y));
}

bool
Playfield::is_at(int, int)
{
  return geom::contains(viewport, gui_manager.get_pointer_pixels());
}

Vector2i
Playfield::pointer_position() const
{
  return gui_manager.get_pointer_pixels() - geom::ioffset(viewport.topleft().as_vec());
}

void
Playfield::resize()
{
  Size const pixels = Display::get_pixel_size();
  int const width = std::min(pixels.width(), server->get_world()->get_width());
  int const height = std::min(pixels.height(), server->get_world()->get_height());
  viewport = Rect(Vector2i((pixels.width() - width)/2, (pixels.height() - height)/2),
                  Size(width, height));
  auto const center = state.get_pos();
  state.set_size(width, height);
  state.set_pos(center);
  scene_context->set_rect(viewport);
}

} // namespace pingus

/* EOF */
