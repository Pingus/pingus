// $Id: miner.cpp 3216 2007-09-22 01:47:03Z grumbel $
////  Pingus - A free Lemmings clone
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

#include "pingus/actions/miner.hpp"

#include "engine/display/scene_context.hpp"
#include "engine/sound/sound.hpp"
#include "pingus/particles/pingu_particle_holder.hpp"
#include "pingus/pingu.hpp"
#include "pingus/pingu_enums.hpp"
#include "pingus/world.hpp"

namespace pingus::actions {

namespace {
constexpr int mine_interval = 4;
}

Miner::Miner (Pingu* p) :
  PinguAction(p),
  miner_radius("pingus/common/miner_radius"),
  miner_radius_left("pingus/common/miner_radius_left"),
  miner_radius_right("pingus/common/miner_radius_right"),
  clock(look_animation("miner").make_directional_clock()),
  delay_count(0)
{
}

void
Miner::update()
{
  clock[pingu->direction()].update();

  delay_count += 1;

  if (delay_count % mine_interval == 0)
  {
    if (rel_getpixel(0, -1) == Groundtype::GP_NOTHING)
    {
      // stop mining when in the air
      mine(true);
      pingu->set_action(ActionName::WALKER);
    }
    else if (rel_getpixel(0, -1) == Groundtype::GP_SOLID ||
             rel_getpixel(0, pingu_height) == Groundtype::GP_SOLID)
    {
      // stop mining when hitting solid ground
      if (rel_getpixel(0, -1) == Groundtype::GP_SOLID)
        pingus::sound::PingusSound::play_sound("chink");

      mine(true);

      // stop pingu from walking further into the solid.
      pingu->direction().change();

      pingu->set_action(ActionName::WALKER);
    }
    else
    {
      // mine and walk forward
      mine(false);
      pingu->set_pos(pingu->get_xi() + pingu->direction(),
                     pingu->get_yi() + 1);
    }
  }
}

void
Miner::mine(bool final)
{
  World& world = *pingu->get_world();
  // The pick reaches the ground on frame 4. Several cuts make up a swing.
  if (!final && clock[pingu->direction()].entered_frame(4, mine_interval))
  {
    world.get_pingu_particle_holder()->add_dig_effect(
      pingu->get_xi(), pingu->get_yi() + 1, pingu->direction());
  }

  auto const& final_radius = pingu->direction().is_left() ? miner_radius_left : miner_radius_right;
  auto const& radius = final ? final_radius : miner_radius;
  world.remove(radius,
               pingu->get_xi() - radius.get_width() / 2 + pingu->direction(),
               pingu->get_yi() - radius.get_height() + 2);
}

void
Miner::get_look(PinguLook& look) const
{
  look.add("miner", clock[pingu->direction()].frame());
}

} // namespace pingus::actions

/* EOF */
