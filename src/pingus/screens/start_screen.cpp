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

#include "pingus/screens/start_screen.hpp"

#include <algorithm>

#include <strut/to_string.hpp>

#include "engine/display/display.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/gui/surface_button.hpp"
#include "engine/screen/screen_manager.hpp"
#include "pingus/config_manager.hpp"
#include "pingus/fonts.hpp"
#include "pingus/game_time.hpp"
#include "pingus/gettext.h"
#include "pingus/globals.hpp"
#include "pingus/screens/game_session.hpp"
#include "pingus/sound_event.hpp"
#include "pingus/string_format.hpp"

namespace pingus {

class StartScreenComponent : public pingus::gui::Component
{
private:
  PingusLevel plf;
  Sprite background;
  Sprite blackboard;
  std::string description;
  Connection language_change;

public:
  StartScreenComponent(PingusLevel const& plf);
  void draw(DrawingContext& gc) override;
  ~StartScreenComponent() override { language_change.disconnect(); }

private:
  void update_description();
};

class StartScreenOkButton : public pingus::gui::SurfaceButton
{
private:
  StartScreen* parent;
public:
  StartScreenOkButton(StartScreen* p)
    : pingus::gui::SurfaceButton(Display::get_width()/2 + 245,
                         Display::get_height()/2 + 150,
                         "core/start/ok",
                         "core/start/ok_clicked",
                         "core/start/ok_hover"),
      parent(p)
  {
  }

  void draw(DrawingContext& gc) override {
    SurfaceButton::draw(gc);
    gc.print_center(pingus::fonts::chalk_normal, Vector2i(x_pos + 30, y_pos - 20), _("Play"));
  }

  bool is_at(int x, int y) override {
    return x > x_pos && x < x_pos + button_surface.get_width()
      && y > y_pos - 20 && y < y_pos + button_surface.get_height();
  }

  void on_click() override
  {
    sound_event("level-started").play();
    parent->start_game();
  }

  void on_pointer_enter() override
  {
    SurfaceButton::on_pointer_enter();
    sound_event("menu-hover").play();
  }

private:
  StartScreenOkButton(StartScreenOkButton const&);
  StartScreenOkButton & operator=(StartScreenOkButton const&);
};

class StartScreenAbortButton
  : public pingus::gui::SurfaceButton
{
private:
  StartScreen* parent;

public:
  StartScreenAbortButton(StartScreen* p)
    : pingus::gui::SurfaceButton(Display::get_width()/2 - 300,
                         Display::get_height()/2 + 200,
                         "core/start/back",
                         "core/start/back_clicked",
                         "core/start/back_hover"),
      parent(p)
  {
  }

  void draw(DrawingContext& gc) override {
    SurfaceButton::draw(gc);
    gc.print_center(pingus::fonts::chalk_normal, Vector2i(x_pos + 55, y_pos), _("Back"));
  }

  void on_click() override {
    parent->cancel_game();
  }

  void on_pointer_enter() override
  {
    SurfaceButton::on_pointer_enter();
    sound_event("menu-hover").play();
  }

private:
  StartScreenAbortButton(StartScreenAbortButton const&);
  StartScreenAbortButton & operator=(StartScreenAbortButton const&);
};

StartScreenComponent::StartScreenComponent(PingusLevel const& p) :
  plf(p),
  background("core/menu/wood"),
  blackboard("core/menu/blackboard"),
  description(),
  language_change()
{
  update_description();
  language_change = config_manager.on_language_change.connect(
    [this](tinygettext::Language const&) { update_description(); });
}

void
StartScreenComponent::draw(DrawingContext& gc)
{
  // Paint the background wood panel
  for(int y = 0; y < gc.get_height(); y += background.get_height())
    for(int x = 0; x < gc.get_width(); x += background.get_width())
      gc.draw(background, Vector2i(x, y));

  gc.draw(blackboard, Vector2i(gc.get_width()/2, gc.get_height()/2));

  int left_x  = gc.get_width()/2 - 150;
  int right_x = gc.get_width()/2 + 150;
  int y = gc.get_height()/2 + 117;

  gc.print_fitted(fonts::chalk_large, geom::origin::TOP_CENTER,
                  {gc.get_width()/2, gc.get_height()/2 - 230}, {620, 48},
                  _(plf.get_levelname()));

  gc.print_fitted(fonts::chalk_normal, geom::origin::TOP_LEFT,
                  {gc.get_width()/2 - 300, gc.get_height()/2 - 170}, {600, 270},
                  description);

  auto const row = [&](std::string const& label, std::string const& value) {
    int const space = right_x - left_x - 12;
    int const value_width = std::min(space / 2, fonts::chalk_normal.get_size(value).width());
    gc.print_fitted(fonts::chalk_normal, geom::origin::TOP_LEFT, {left_x, y},
                    {space - value_width, 26}, label);
    gc.print_fitted(fonts::chalk_normal, geom::origin::TOP_RIGHT, {right_x, y},
                    {value_width, 26}, value);
    y += 30;
  };
  row(_("Number of Pingus: "), strut::to_string(plf.get_number_of_pingus()));
  row(_("Number to Save: "), strut::to_string(plf.get_number_to_save()));
  row(_("Time: "), GameTime::ticks_to_realtime_string(plf.get_time()));

  gc.print_fitted(fonts::chalk_small, geom::origin::TOP_CENTER,
                  {gc.get_width()/2, gc.get_height()/2 + 215}, {360, 24},
                  _("Author: ") + plf.get_author());

  if (globals::developer_mode)
  {
    gc.print_center(pingus::fonts::chalk_small, Vector2i(gc.get_width()/2, gc.get_height()-50), plf.get_resname());
  }
}

void
StartScreenComponent::update_description()
{
  description = StringFormat::break_line(_(plf.get_description()), 600, fonts::chalk_normal);
}

StartScreen::StartScreen(PingusLevel const& arg_plf) :
  plf(arg_plf),
  abort_button(),
  ok_button()
{
  gui_manager->create<StartScreenComponent>(plf);
  ok_button = gui_manager->create<StartScreenOkButton>(this);
  abort_button = gui_manager->create<StartScreenAbortButton>(this);
}

StartScreen::~StartScreen()
{

}

void
StartScreen::on_fast_forward_press()
{
  start_game();
}

void
StartScreen::on_pause_press()
{
  start_game();
}

void
StartScreen::on_escape_press()
{
  cancel_game();
}

void
StartScreen::start_game()
{
  ScreenManager::instance()->replace_screen(std::make_shared<GameSession>(plf, true));
}

void
StartScreen::cancel_game()
{
  ScreenManager::instance()->pop_screen();
}

void
StartScreen::resize(Size const& size_)
{
  GUIScreen::resize(size_);

  abort_button->set_pos(size.width() /2 - 300, size.height()/2 + 200);
  ok_button   ->set_pos(size.width()/2 + 245, size.height()/2 + 150);
}

} // namespace pingus

/* EOF */
