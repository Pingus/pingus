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

#include "util/reader.hpp"
#include "pingus/screens/pingus_menu.hpp"

#include "editor/editor_screen.hpp"
#include "engine/screen/screen_manager.hpp"
#include "engine/sound/sound.hpp"
#include "pingus/community_client.hpp"
#include "pingus/components/menu_button.hpp"
#include "pingus/gettext.h"
#include "pingus/layer_manager.hpp"
#include "pingus/plf_res_mgr.hpp"
#include "pingus/resource.hpp"
#include "pingus/screens/community_screen.hpp"
#include "pingus/screens/credits.hpp"
#include "pingus/screens/level_menu.hpp"
#include "pingus/screens/option_menu.hpp"
#include "pingus/screens/start_screen.hpp"
#include "pingus/screens/story_screen.hpp"
#include "pingus/sound_event.hpp"
#include "pingus/worldmap/worldmap_screen.hpp"
#include "pingus/stat_manager.hpp"

namespace pingus {

PingusMenu::PingusMenu() :
  is_init(),
  hint(),
  help(),
  text_scroll_offset(),
  background(),
  logo(),
  start_button(),
  quit_button(),
  editor_button(),
  contrib_button(),
  options_button(),
  community_button()
{
  is_init = false;

  Size size_(Display::get_width(), Display::get_height());

  start_button = gui_manager->create<MenuButton>(
    this, Vector2i(size_.width()/2 - 125,
                   size_.height()/2 - 20),
    N_("Story"),
    N_("..:: Start the game ::.."));

  editor_button = gui_manager->create<MenuButton>(
    this, Vector2i(size_.width()/2 + 125,
                   size_.height()/2 - 20),
    N_("Editor"),
    N_("..:: Create your own levels ::.."));

  options_button = gui_manager->create<MenuButton>(
    this, Vector2i(size_.width()/2 + 125,
                   size_.height()/2 + 50),
    N_("Options"),
    N_("..:: Configure the game ::.."));

  contrib_button = gui_manager->create<MenuButton>(
    this, Vector2i(size_.width()/2 - 125,
                   size_.height()/2 + 50),
    N_("Levelsets"),
    N_("..:: Play User Built levels ::.."));

#ifndef __EMSCRIPTEN__
  // Closing the browser tab ends the session; an in-game Exit is redundant.
  quit_button = gui_manager->create<MenuButton>(
    this, Vector2i(size_.width()/2,
                   size_.height()/2 + 120),
    N_("Exit"),
    N_("..:: Bye, bye ::.."));
#endif

  if (CommunityClient::available())
    community_button = gui_manager->create<MenuButton>(
      this, Vector2i(), N_("Community"), N_("..:: Share levels with others ::.."));
  position_last_row();

  logo = Sprite("core/misc/logo");

  create_background(Size(Display::get_width(), Display::get_height()));

#ifdef __EMSCRIPTEN__
  help = N_("..:: F10: fps counter   ::   F12: screenshot ::..");
#else
  help = N_("..:: Ctrl-g: mouse grab   ::   F10: fps counter   ::   F11: fullscreen   ::   F12: screenshot ::..");
#endif

  pingus::sound::PingusSound::play_music("pingus-1.it");
}

PingusMenu::~PingusMenu()
{
}

void
PingusMenu::show_credits()
{
  ScreenManager::instance()
    ->push_screen(std::make_shared<Credits>(Pathname("credits/pingus.credits", Pathname::DATA_PATH)));
}

void
PingusMenu::do_quit()
{
  ScreenManager::instance()->pop_screen();
}

void
PingusMenu::do_start(const std::string &filename)
{ // Start the story or worldmap mode
  sound_event("worldmap-started").play();

  std::shared_ptr<pingus::worldmap::WorldmapScreen> worldmap_screen = std::make_shared<pingus::worldmap::WorldmapScreen>();
  worldmap_screen->load(Pathname(filename, Pathname::DATA_PATH));
  ScreenManager::instance()->push_screen(worldmap_screen);

  bool story_seen = false;
  StatManager::instance()->get_bool("tutorial-startstory-seen", story_seen); // FIXME: Hardcoding tutorial is evil
  if (!story_seen)
  {
    auto doc = load_document(Pathname("stories/tutorial_intro.story", Pathname::DATA_PATH));
    ScreenManager::instance()->push_screen(std::make_shared<StoryScreen>(doc.get_mapping()));
    StatManager::instance()->set_bool("tutorial-startstory-seen", true);
  }
}

void PingusMenu::do_edit()
{       // Launch the level editor
  pingus::sound::PingusSound::stop_music();
  ScreenManager::instance()->push_screen(std::make_shared<pingus::editor::EditorScreen>());
}

void
PingusMenu::on_escape_press()
{
  // Hardware Back / Escape: leave the menu (same as Exit on desktop).
  do_quit();
}

void
PingusMenu::draw_background(DrawingContext& gc)
{
  background->draw(gc);

  gc.draw(logo, Vector2i((gc.get_width()/2) - (logo.get_width()/2),
                         gc.get_height()/2 - 280));

  gc.print_left(pingus::fonts::pingus_small, Vector2i(gc.get_width()/2 - 400 + 25, gc.get_height()-140),
                "Pingus " PROJECT_VERSION " - Copyright (C) 1998-2011 Ingo Ruhnke <grumbel@gmail.com>\n"
                "See the file AUTHORS for a complete list of contributors.\n"
                "Pingus comes with ABSOLUTELY NO WARRANTY. This is free software, and you are\n"
                "welcome to redistribute it under certain conditions; see the file COPYING for details.\n");

  gc.draw_fillrect(Rect(0,
                        Display::get_height() - 26,
                        Display::get_width(),
                        Display::get_height()),
                   Color(0, 0, 0, 255));

  gc.print_center(pingus::fonts::pingus_small,
                  Vector2i(gc.get_width() / 2,
                           gc.get_height() - pingus::fonts::pingus_small.get_height() - 8),
                  help.translate());

  if ((false)) // display hint
  {
    gc.print_center(pingus::fonts::pingus_small,
                    Vector2i(gc.get_width() / 2,
                             gc.get_height() - pingus::fonts::pingus_small.get_height()),
                    hint.translate());
  }
}

void
PingusMenu::on_click(MenuButton* button)
{
  if (button == start_button)
  {
    do_start("worldmaps/tutorial.worldmap");
  }
  else if (button == quit_button)
  {
    do_quit();
  }
  else if (button == editor_button)
  {
    do_edit();
  }
  else if (button == contrib_button)
  {
    ScreenManager::instance()->push_screen(std::make_shared<LevelMenu>());
  }
  else if (button == community_button)
  {
    ScreenManager::instance()->push_screen(std::make_shared<CommunityScreen>());
  }
  else if (button == options_button)
  {
    ScreenManager::instance()->push_screen(std::make_shared<OptionMenu>());
  }
}

void
PingusMenu::set_hint(TranslatableString const& str)
{
  hint = str;
}

void
PingusMenu::update(float delta)
{
  background->update(delta);
}

void
PingusMenu::create_background(Size const& size_)
{
  // Recreate the layer manager in the new size
  background = std::unique_ptr<LayerManager>(new LayerManager());

  Surface layer1 = Resource::load_surface("core/menu/layer1");
  Surface layer2 = Resource::load_surface("core/menu/layer2");
  Surface layer3 = Resource::load_surface("core/menu/layer3");
  Surface layer4 = Resource::load_surface("core/menu/layer4");
  Surface layer5 = Resource::load_surface("core/menu/layer5");

  int w = size_.width();
  int h = size_.height();

  Size base(800, 600);

  // We only need to scale the background main menu images if the screen
  // resolution is not default
  if (w != base.width() ||
      h != base.height())
  {
    layer1 = layer1.scale(w, 185 * h / base.height());
    layer2 = layer2.scale(w, 362 * h / base.height());
    layer3 = layer3.scale(w, 306 * h / base.height());
    layer4 = layer4.scale(w, 171 * h / base.height());
    layer5 = layer5.scale(302 * w / base.width(), 104 * h / base.height());

    background->add_layer(Sprite(layer1), 0, 0, 12, 0);
    background->add_layer(Sprite(layer2), 0, 150 * static_cast<float>(h) / static_cast<float>(base.height()), 25, 0);
    background->add_layer(Sprite(layer3), 0, 200 * static_cast<float>(h) / static_cast<float>(base.height()), 50, 0);
    background->add_layer(Sprite(layer4), 0, 429 * static_cast<float>(h) / static_cast<float>(base.height()), 100, 0);
    background->add_layer(Sprite(layer5), 0, 500 * static_cast<float>(h) / static_cast<float>(base.height()), 200, 0);
  }
  else
  {
    background->add_layer(Sprite(layer1), 0, 0, 12, 0);
    background->add_layer(Sprite(layer2), 0, 150, 25, 0);
    background->add_layer(Sprite(layer3), 0, 200, 50, 0);
    background->add_layer(Sprite(layer4), 0, 429, 100, 0);
    background->add_layer(Sprite(layer5), 0, 500, 200, 0);
  }
}

void
PingusMenu::resize(Size const& size_)
{
  GUIScreen::resize(size_);
  create_background(size);

  start_button->set_pos(size.width()/2 - 125,
                        size.height()/2 - 20);

  editor_button->set_pos(size.width()/2 + 125,
                         size.height()/2 - 20);

  contrib_button->set_pos(size.width()/2 - 125,
                          size.height()/2 + 50);

  options_button->set_pos(size.width()/2 + 125,
                          size.height()/2 + 50);

  position_last_row();
}

void
PingusMenu::position_last_row()
{
  // Exit stays centered in builds without the community helper.
  int const offset = community_button && quit_button ? 125 : 0;
  if (community_button)
    community_button->set_pos(size.width()/2 - offset, size.height()/2 + 120);
  if (quit_button)
    quit_button->set_pos(size.width()/2 + offset, size.height()/2 + 120);
}

} // namespace pingus

/* EOF */
