// Pingus - A free Lemmings clone
// Copyright (C) 2002 Ingo Ruhnke <grumbel@gmail.com>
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

#include "pingus/screens/demo_session.hpp"

#include <algorithm>
#include <iostream>
#include <functional>
#include <utility>

#include <logmich/log.hpp>

#include "engine/gui/gui_manager.hpp"
#include "engine/gui/surface_button.hpp"
#include "engine/screen/screen_manager.hpp"
#include "pingus/components/pingus_counter.hpp"
#include "pingus/components/playfield.hpp"
#include "pingus/components/smallmap.hpp"
#include "pingus/components/button_panel.hpp"
#include "pingus/globals.hpp"
#include "pingus/pingus_demo.hpp"
#include "pingus/server.hpp"
#include "pingus/sound_event.hpp"
#include "pingus/world.hpp"

namespace pingus {

class BButton : public pingus::gui::SurfaceButton
{
private:
  Sprite highlight;
  std::function<void(void)> callback;
  std::function<bool(void)> highlight_func;

public:
  BButton(int x, int y, std::string const& name,
          std::function<void (void)> callback_,
          std::function<bool(void)> highlight_func_ = []{ return false; }) :
    SurfaceButton(x, y, name, name + "-pressed", name + "-hover"),
    highlight("core/demo/highlight"),
    callback(std::move(callback_)),
    highlight_func(std::move(highlight_func_))
  {}

  void draw (DrawingContext& gc) override
  {

    if (highlight_func())
    {
      gc.draw(button_pressed_surface, Vector2i(x_pos, y_pos));
      gc.draw(highlight, Vector2i(x_pos, y_pos));
    }
    else
    {
      SurfaceButton::draw(gc);
    }
  }

  void on_click() override {
    callback();
  }
};

DemoSession::DemoSession(Pathname const& pathname_) :
  pathname(pathname_),
  server(),
  demo(),
  events(),
  pcounter(),
  playfield(),
  small_map(),
  fastforward_button(),
  pause_button(),
  restart_button(),
  playback(),
  fast_forward(false)
{
  // Load Demo file
  demo = std::unique_ptr<PingusDemo>(new PingusDemo(pathname));

  events = demo->get_events();
  // Reverse the vector so that we can use pop_back()
  std::reverse(events.begin(), events.end());

  // Create server
  PingusLevel plf(Pathname("levels/" + demo->get_levelname()  + ".pingus", Pathname::DATA_PATH));

  if (plf.get_checksum() != demo->get_checksum())
  {
    log_warn("checksum missmatch between demo ({}) and level ({})",
             demo->get_checksum(), plf.get_checksum());
  }

  server   = std::unique_ptr<Server>(new Server(plf, false));

  update_demo(); // Include actions assigned while paused at tick zero.

  // Create GUI
  pcounter = gui_manager->create<PingusCounter>(server.get());
  gui_manager->create<ButtonPanel>(server.get(), Vector2i(0, (size.height() - 100)/2));

  playfield = gui_manager->create<Playfield>(server.get(), nullptr, *gui_manager, playback);

  small_map = gui_manager->create<SmallMap>(server.get(), playfield, Rect(geom::ipoint(5, size.height() - 105), Size(175, 100)));

  fastforward_button = gui_manager->create<BButton>(32+50, 32, "core/demo/fastforward",
                                                    std::bind(&DemoSession::on_fast_forward_press, this),
                                                    std::bind(&DemoSession::is_fast_forward, this));
  pause_button = gui_manager->create<BButton>(32,  32, "core/demo/pause",
                                              std::bind(&DemoSession::on_pause_press, this),
                                              std::bind(&DemoSession::is_pause, this));
  restart_button = gui_manager->create<BButton>(size.width() - 32 - 48, 32, "core/demo/reload",
                                                std::bind(&DemoSession::restart, this));
}

DemoSession::~DemoSession()
{
}

/** Pass a delta to the screen */
void
DemoSession::update(float delta)
{
  GUIScreen::update(delta);

  if (server->is_finished())
  {
    ScreenManager::instance()->pop_screen();
  }
  else
  {
    int const ticks = playback.advance(delta, globals::game_speed);
    for (int i = 0; i < ticks && !server->is_finished(); ++i)
    {
      server->update();
      update_demo();
    }
  }
}

void
DemoSession::update_demo()
{
  while(!events.empty() && events.back().time_stamp == server->get_time())
  {
    ServerEvent& event = events.back();

    if ((false))
    {
      std::cout << "Sending: ";
      event.write(std::cout);
    }

    event.send(server.get());
    events.pop_back();
  }

  // Check for unexpected things (might happen if the demo file is broken)
  if (!events.empty() && events.back().time_stamp < server->get_time())
  {
    log_info("DemoPlayer Bug: We missed a timestamp: {}", events.back().time_stamp);
  }
}

void
DemoSession::on_pause_press()
{
  if (is_pause())
    playback.set_mode(fast_forward ? Playback::FastForward : Playback::Normal);
  else
    playback.set_mode(Playback::Paused);
}

void
DemoSession::on_fast_forward_press()
{
  fast_forward = !fast_forward;
  if (is_pause())
    sound_event("demo-speed-selected").play();
  else
    playback.set_mode(fast_forward ? Playback::FastForward : Playback::Normal);
}

void
DemoSession::on_escape_press()
{
  log_info("Escape Pressed");
  server->send_finish_event();
  ScreenManager::instance()->pop_screen();
}

void
DemoSession::on_scroller_move(float x, float y)
{
  // FIXME: Rounding considered evil?
  playfield->scroll(static_cast<int>(-x),
                    static_cast<int>(-y));
}

void
DemoSession::restart()
{
  if (playback.mode() == Playback::FastForward)
    playback.set_mode(Playback::Normal);
  else
    sound_event("demo-restarted").play();

  ScreenManager::instance()->replace_screen(std::make_shared<DemoSession>(pathname));
}

void
DemoSession::resize(Size const& size_)
{
  GUIScreen::resize(size_);

  playfield->resize();

  fastforward_button->set_pos(32+50, 32);
  pause_button->set_pos(32,  32);
  restart_button->set_pos(size.width() - 32 - 48, 32);

  small_map->set_rect(Rect(geom::ipoint(5, size.height() - 105), Size(175, 100)));
}

} // namespace pingus

/* EOF */
