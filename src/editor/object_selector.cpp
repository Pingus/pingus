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

#include "editor/object_selector.hpp"

#include "editor/generic_level_obj.hpp"
#include "editor/gui_style.hpp"
#include "editor/icon_button.hpp"
#include "editor/level_obj.hpp"
#include "editor/group_level_obj.hpp"
#include "editor/object_selector_set.hpp"
#include "editor/object_selector_list_objects.hpp"
#include "pingus/gettext.h"
#include "pingus/globals.hpp"
#include "pingus/resource.hpp"
#include "util/system.hpp"

namespace pingus::editor {

ObjectSelector::ObjectSelector(EditorScreen* editor_, Rect const& rect_) :
  GroupComponent(rect_, false),
  editor(editor_),
  button_pos(0,0),
  object_list(),
  gp_ground_set(),
  gp_solid_set(),
  gp_bridge_set(),
  gp_transparent_set(),
  gp_remove_set(),
  hotspot_set(),
  background_set(),
  entrance_set(),
  exit_set(),
  liquid_set(),
  trap_set(),
  weather_set(),
  worldobj_set(),
  prefab_set()
{
  object_list = create<ObjectSelectorList>(editor, this,
                                           Rect(2, 2 + 60 + 2, rect.width() - 2, rect.height() - 2));

  gp_ground_set  = create_gp_ground();
  gp_solid_set   = create_gp_solid();
  gp_bridge_set  = create_gp_bridge();
  gp_transparent_set = create_gp_transparent();
  gp_remove_set  = create_gp_remove();
  hotspot_set    = create_hotspot();
  background_set = create_background();
  entrance_set   = create_entrance();
  exit_set       = create_exit();
  liquid_set     = create_liquid();
  trap_set       = create_trap();
  weather_set    = create_weather();
  worldobj_set   = create_worldobj();
  prefab_set     = create_prefab();

  add_button("core/editor/obj_entrance",   N_("Entrance"), entrance_set.get());
  add_button("core/editor/obj_gp_ground",  N_("Groundpiece (ground)"), gp_ground_set.get());
  add_button("core/editor/obj_gp_solid",   N_("Groundpiece (solid)"), gp_solid_set.get());
  add_button("core/editor/obj_gp_bridge",  N_("Groundpiece (bridge)"), gp_bridge_set.get());
  add_button("core/editor/obj_gp_transparent", N_("Groundpiece (transparent)"), gp_transparent_set.get());
  add_button("core/editor/obj_gp_remove",  N_("Groundpiece (remove)"), gp_remove_set.get());
  add_button("core/editor/obj_hotspot",    N_("Hotspot"), hotspot_set.get());
  add_button("core/editor/obj_background", N_("Background"), background_set.get());
  // -------------------------------
  add_button("core/editor/obj_exit",     N_("Exit"), exit_set.get());
  add_button("core/editor/obj_liquid",   N_("Liquid"), liquid_set.get());
  add_button("core/editor/obj_trap",     N_("Trap"), trap_set.get());
  add_button("core/editor/obj_weather",  N_("Weather"), weather_set.get());
  add_button("core/editor/obj_worldobj", N_("Special Object"), worldobj_set.get());
  add_button("core/editor/obj_prefab",   N_("Prefab Object"), prefab_set.get());

  object_list->set_objects(entrance_set.get());
}

ObjectSelector::~ObjectSelector()
{
}

void
ObjectSelector::draw_background(DrawingContext& parent_gc)
{
  GUIStyle::draw_raised_box(parent_gc, Rect(0,0, rect.width(), rect.height()));
}

void
ObjectSelector::add_button(std::string const& image, TranslatableString const& tooltip,
                           ObjectSelectorSet* set)
{
  Vector2i const pos(2 + button_pos.x() * 30, 2 + button_pos.y() * 30);
  create<IconButton>(IconButton::Style::Tab, pos, image, tooltip,
                     [this, set] { object_list->set_objects(set); },
                     [this, set] { return object_list->is_showing(set); });

  button_pos += geom::ioffset(1, 0);
  if (button_pos.x() > 7)
  {
    button_pos = Vector2i(0, button_pos.y() + 1);
  }
}

void
ObjectSelector::scroll_up()
{
  object_list->scroll(+48.0f);
}

void
ObjectSelector::scroll_down()
{
  object_list->scroll(-48.0f);
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_groundpiece(std::string const& prefix, std::string const& type)
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);

  std::vector<std::string> lst = Resource::resmgr.get_section(prefix);
  for(std::vector<std::string>::const_iterator i = lst.begin(); i != lst.end(); ++i)
  {
    //sprite.scale(48, 48);
    set->add(std::make_unique<Groundpiece>(*i, type));
  }

  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_gp_ground()
{
  return create_groundpiece("groundpieces/ground", "ground");
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_gp_solid()
{
  return create_groundpiece("groundpieces/solid", "solid");
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_gp_bridge()
{
  return create_groundpiece("groundpieces/bridge", "bridge");
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_gp_transparent()
{
  return create_groundpiece("groundpieces/transparent", "transparent");
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_gp_remove()
{
  return create_groundpiece("groundpieces/remove", "remove");
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_hotspot()
{
  std::unique_ptr<ObjectSelectorSet> set(new ObjectSelectorSet(object_list, 48, 48));

  std::vector<std::string> lst = Resource::resmgr.get_section("hotspots");
  for(std::vector<std::string>::const_iterator i = lst.begin(); i != lst.end(); ++i)
    set->add(std::make_unique<Hotspot>(*i));

  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_background()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);

  set->add(std::make_unique<SolidColorBackground>());
  set->add(std::make_unique<StarfieldBackground>());

  std::vector<std::string> lst = Resource::resmgr.get_section("textures");
  for(std::vector<std::string>::const_iterator i = lst.begin(); i != lst.end(); ++i)
    set->add(std::make_unique<SurfaceBackground>(*i));

  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_entrance()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);

  set->add(std::make_unique<Entrance>());

  // prefab entrances
  auto directory = Pathname("prefabs/entrances", Pathname::DATA_PATH).opendir(".prefab");
  for(auto i = directory.begin(); i != directory.end(); ++i)
  {
    set->add(std::make_unique<Prefab>(System::cut_file_extension(i->get_raw_path())));
  }

  if (globals::developer_mode)
  {
    // entrance hotspots
    std::vector<std::string> lst = Resource::resmgr.get_section("entrances");
    for(std::vector<std::string>::const_iterator i = lst.begin(); i != lst.end(); ++i)
    {
      if (*i != "entrances/generic")
        set->add(std::make_unique<Hotspot>(*i, 100));
    }
  }

  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_exit()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);

  std::vector<std::string> lst = Resource::resmgr.get_section("exit");
  for(std::vector<std::string>::const_iterator i = lst.begin(); i != lst.end(); ++i)
  {
    set->add(std::make_unique<Exit>(*i));
  }

  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_liquid()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);

  std::vector<std::string> lst = Resource::resmgr.get_section("liquids");
  for(std::vector<std::string>::const_iterator i = lst.begin(); i != lst.end(); ++i)
  {
    set->add(std::make_unique<Liquid>(*i));
  }

  // prefab liquids
  auto directory = Pathname("prefabs/liquids", Pathname::DATA_PATH).opendir(".prefab");
  for(auto i = directory.begin(); i != directory.end(); ++i)
  {
    set->add(std::make_unique<Prefab>(System::cut_file_extension(i->get_raw_path())));
  }

  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_trap()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);
  set->add(std::make_unique<Guillotine>());
  set->add(std::make_unique<LaserExit>());
  set->add(std::make_unique<FakeExit>());
  set->add(std::make_unique<Hammer>());
  set->add(std::make_unique<Smasher>());
  set->add(std::make_unique<Spike>());
  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_weather()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);
  set->add(std::make_unique<RainGenerator>());
  set->add(std::make_unique<SnowGenerator>());
  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_worldobj()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);
  set->add(std::make_unique<Teleporter>());
  set->add(std::make_unique<TeleporterTarget>());
  set->add(std::make_unique<IceBlock>());
  set->add(std::make_unique<Conveyorbelt>());
  set->add(std::make_unique<SwitchDoorDoor>());
  set->add(std::make_unique<SwitchDoorSwitch>());
  return set;
}

std::unique_ptr<ObjectSelectorSet>
ObjectSelector::create_prefab()
{
  auto set = std::make_unique<ObjectSelectorSet>(object_list, 48, 48);

  // FIXME: doesn't recurse down the prefabs/ directory
  auto directory = Pathname("prefabs/misc", Pathname::DATA_PATH).opendir(".prefab");
  for(auto i = directory.begin(); i != directory.end(); ++i)
  {
    set->add(std::make_unique<Prefab>(System::cut_file_extension(i->get_raw_path())));
  }

  return set;
}

void
ObjectSelector::update_layout()
{
  GroupComponent::update_layout();
  object_list->set_rect(Rect(2, 2 + 60 + 2, rect.width() - 2, rect.height() - 2));
}

} // namespace pingus::editor

/* EOF */
