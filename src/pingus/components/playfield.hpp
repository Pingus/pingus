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

#ifndef HEADER_PINGUS_PINGUS_COMPONENTS_PLAYFIELD_HPP
#define HEADER_PINGUS_PINGUS_COMPONENTS_PLAYFIELD_HPP

#include <memory>

#include "engine/display/camera2d.hpp"
#include "engine/display/scene_context.hpp"
#include "engine/gui/component.hpp"
#include "math/rect.hpp"
#include "pingus/capture_rectangle.hpp"

namespace pingus {

class Pingu;
class World;
class Server;
class GameSession;
class Playback;
class ButtonPanel;
class View;

/** The playfield uses framebuffer pixels for both rendering and picking.
    Read the original pointer from the GUI manager before rounding to UI units. */
class Playfield : public gui::Component
{
private:
  gui::GUIManager const& gui_manager;
  Server* server;
  GameSession* session;
  Playback const& playback;

  Pingu* current_pingu;
  bool mouse_scrolling;
  /** True when scroll was started by primary (empty-area drag), not RMB. */
  bool primary_scroll_drag;
  /** Set after the first real pointer move — avoids (0,0) edge auto-scroll. */
  bool mouse_pos_valid;
  int  scroll_speed;

  Vector2i scroll_center;

  std::unique_ptr<SceneContext> scene_context;
  Camera2D camera;
  CaptureRectangle capture_rectangle;

  Vector2i mouse_pos;
  Vector2i drag_origin;
  /** Touch press on a penguin waits for release so a second finger can pinch. */
  bool touch_tap;
  bool pinching;
  Vector2i touch_tap_pos;

public:
  Playfield(Server*, GameSession*, gui::GUIManager const& gui_manager, Playback const& playback);
  ~Playfield() override;

  /** Returns the point onto which the Playfield is currently focused
      (ie. center of the Playfield) in WorldCO */
  Vector2i get_pos() const;

  void scroll (int x, int y);

  void set_viewpoint(int, int);

  void draw(DrawingContext& gc) override;
  void update(float delta) override;
  Pingu* current_pingu_find(Vector2f const& pos);

  void on_primary_button_press (int x, int y) override;
  void on_primary_button_release (int x, int y) override;
  void on_secondary_button_press (int x, int y) override;
  void on_secondary_button_release (int x, int y) override;
  void on_pointer_move (int x, int y) override;
  void on_mouse_wheel(float x, float y) override;
  void on_pinch(pingus::input::PinchEvent const& ev) override;
  void on_key_pressed(pingus::input::KeyboardEvent const& ev) override;

  void enable_scroll_mode();
  void do_scrolling();
  void disable_scroll_mode();

  bool is_at(int x, int y) override;
  void resize();
  Rect get_viewport() const { return camera.viewport(); }
  void restore_view(Camera2D::View const& view) { camera.restore(view); }
  Camera2D const& get_camera() const { return camera; }
  void reset_zoom(bool fit);
  void cancel_drag() override;

private:
  Vector2i pointer_position() const;
  void command_pingu(Vector2i const& pointer);
  void resume_touch_scroll();

  Playfield (Playfield const&);
  Playfield& operator= (Playfield const&);
};

} // namespace pingus

#endif

/* EOF */
