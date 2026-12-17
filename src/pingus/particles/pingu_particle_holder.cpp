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

#include "pingus/particles/pingu_particle_holder.hpp"

#include "engine/display/scene_context.hpp"
#include "pingus/collision_map.hpp"
#include "pingus/ground_map.hpp"
#include "pingus/world.hpp"

namespace pingus::particles {

const float x_collision_decrease = 0.3f;
const float y_collision_decrease = 0.6f;

PinguParticleHolder::PinguParticle::PinguParticle (int x, int y, Random& rng)
  : livetime(50 + rng.next_int(75)),
    use_frame2(rng.next_int(5) == 0),
    pos(static_cast<float>(x), static_cast<float>(y)),
    velocity(rng.next_float() * 7 - 3.5f,
             rng.next_float() * -9)
{
}

PinguParticleHolder::PinguParticleHolder(World& world_) :
  world(&world_),
  surface("particles/pingu_explo"),
  particles()
{
}

void
PinguParticleHolder::add_particle (int x, int y)
{
  int i = 0;

  // fill gaps from dead entries
  for (std::vector<PinguParticle>::iterator it=particles.begin(); it != particles.end(); ++it)
  {
    if (!it->livetime)
    {
      *it = PinguParticle(x, y, world->get_fx_random());
      ++i;
    }
  }

  // allocate space for all remaining particles at once
  particles.reserve(particles.size() + 50 - static_cast<size_t>(i));

  // create remaining entries
  for (; i < 50; ++i)
    particles.push_back(PinguParticle(x, y, world->get_fx_random()));
}

void
PinguParticleHolder::add_dig_effect(int x, int y, int direction)
{
  int const ground = world->get_colmap()->getpixel(x, y);
  if (ground != Groundtype::GP_GROUND && ground != Groundtype::GP_BRIDGE)
    return;

  // Limit each tool separately so a continuous drill cannot mute the pick.
  int& delay = direction ? pick_sound_delay : drill_sound_delay;
  if (delay == 0)
  {
    world->play_sound_event(direction ? "miner-strike" : "digger-drill", Vector2f(x, y));
    delay = dig_sound_interval;
  }

  Color const color = world->get_gfx_map()->get_pixel(x, y);
  if (!color.a)
    return;

  // Vary the arcs locally without advancing the random stream used by snow.
  Random rng(static_cast<uint32_t>(world->get_time()) + static_cast<uint32_t>(x));
  if (!direction)
  {
    // Alternate sides every two rows. The higher chip stays in the air
    // as the next pair flies out on the opposite side.
    int const side = (y / 2) % 2 ? 1 : -1;
    chips.push_back({{x + side * 7, y - 2},
                     {side * 0.5f, -2.3f - rng.next_float() * 0.3f}, color, chip_lifetime});
    chips.push_back({{x + side * 6, y - 2},
                     {side * 0.95f, -1.55f - rng.next_float() * 0.4f}, color, chip_lifetime});
    return;
  }

  for (int side : {-1, 1})
  {
    // Toss one chip above the pick and the other past the Pingu's back.
    int const offset = direction * 9 + side;
    float const speed = (side == direction ? 0.65f : 1.7f) + rng.next_float() * 0.25f;
    float const lift = 2.05f + rng.next_float() * 0.4f;
    chips.push_back({{x + offset, y - 2},
                     {side * speed, -lift}, color, chip_lifetime});
  }
}

void
PinguParticleHolder::add_bash_effect(int x, int y, int direction)
{
  Random rng(static_cast<uint32_t>(world->get_time()) + static_cast<uint32_t>(x));
  for (int height : {-4, 0, 4})
  {
    int const ground = world->get_colmap()->getpixel(x, y + height);
    if (ground != Groundtype::GP_GROUND && ground != Groundtype::GP_BRIDGE)
      continue;

    if (bash_sound_delay == 0)
    {
      world->play_sound_event("basher-strike", Vector2f(x, y));
      bash_sound_delay = dig_sound_interval;
    }

    Color const color = world->get_gfx_map()->get_pixel(x, y + height);
    if (!color.a)
      continue;

    // The middle chip travels furthest while the others fan out vertically.
    float const speed = (height == 0 ? 1.35f : 0.35f) + rng.next_float() * 0.45f;
    float const lift = 1.05f - 0.13f * height + rng.next_float() * 0.4f;
    chips.push_back({{x, y + height}, {-direction * speed, -lift}, color, chip_lifetime});
  }
}

void
PinguParticleHolder::update()
{
  if (pick_sound_delay > 0)
    --pick_sound_delay;
  if (drill_sound_delay > 0)
    --drill_sound_delay;
  if (bash_sound_delay > 0)
    --bash_sound_delay;

  for (auto& chip : chips)
  {
    chip.pos += chip.velocity;
    chip.velocity.y += world->get_gravity();
    --chip.life;
  }
  std::erase_if(chips, [](Chip const& chip) { return chip.life <= 0; });

  // update all contained particles
  for (std::vector<PinguParticle>::iterator it=particles.begin(); it != particles.end(); ++it)
  {
    // skip dead particles
    if (!it->livetime)
      continue;

    float tmp_x_add = 0.0f;
    float tmp_y_add = 0.0f;

    // Simulated gravity
    it->velocity.y += world->get_gravity();

    if (it->velocity.y > 0)
    {
      for (tmp_y_add = it->velocity.y; tmp_y_add >= 1.0f; --tmp_y_add)
      {
        if (world->get_colmap()->getpixel(static_cast<int>(it->pos.x), static_cast<int>(it->pos.y)))
        {
          it->velocity.y *= -y_collision_decrease;
          tmp_y_add = -tmp_y_add;
          --it->pos.y;
          break;
        }
        ++it->pos.y;
      }
      it->pos.y += tmp_y_add;
    }
    else
    {
      for (tmp_y_add = it->velocity.y; tmp_y_add <= -1.0f; ++tmp_y_add)
      {
        if (world->get_colmap()->getpixel(static_cast<int>(it->pos.x), static_cast<int>(it->pos.y)))
        {
          it->velocity.y *= -y_collision_decrease;
          tmp_y_add = -tmp_y_add;
          ++it->pos.y;
          break;
        }
        --it->pos.y;
      }
      it->pos.y += tmp_y_add;
    }

    if (it->velocity.x > 0)
    {
      for (tmp_x_add = it->velocity.x; tmp_x_add >= 1.0f; --tmp_x_add)
      {
        if (world->get_colmap()->getpixel(static_cast<int>(it->pos.x), static_cast<int>(it->pos.y)))
        {
          it->velocity.x *= -x_collision_decrease;
          tmp_x_add = -tmp_x_add;
          --it->pos.x;
          break;
        }
        ++it->pos.x;
      }
      it->pos.x += tmp_x_add;
    }
    else
    {
      for (tmp_x_add = it->velocity.x; tmp_x_add <= -1.0f; ++tmp_x_add)
      {
        if (world->get_colmap()->getpixel(static_cast<int>(it->pos.x), static_cast<int>(it->pos.y)))
        {
          it->velocity.x *= -x_collision_decrease;
          tmp_x_add = -tmp_x_add;
          ++it->pos.x;
          break;
        }
        --it->pos.x;
      }
      it->pos.x += tmp_x_add;
    }

    --it->livetime;
  }
}

void
PinguParticleHolder::draw (SceneContext& gc)
{
  for (auto const& chip : chips)
  {
    int const x = static_cast<int>(chip.pos.x);
    int const y = static_cast<int>(chip.pos.y);
    // A chipped corner, bright rim and shaded underside keep the sampled
    // terrain visible against both the tunnel and the surrounding ground.
    int const size = chip.life > 5 ? 4 : 3;
    Color c = chip.color;
    if (chip.life < 6)
      c.a = static_cast<uint8_t>(c.a * chip.life / 6);
    Color const shade(c.r / 3, c.g / 3, c.b / 3, c.a);
    Color const rim((c.r + 255) / 2, (c.g + 255) / 2, (c.b + 255) / 2, c.a);
    gc.color().draw_fillrect(geom::irect(x - 1, y - 1, x + size - 1, y + size - 2), shade);
    gc.color().draw_fillrect(geom::irect(x - 2, y - 1, x + size - 2, y + size - 3), c);
    gc.color().draw_fillrect(geom::irect(x - 1, y - 2, x + size - 3, y - 1), rim);
  }

  for (std::vector<PinguParticle>::iterator it=particles.begin(); it != particles.end(); ++it)
  {
    // skip dead particles
    if (!it->livetime)
      continue;

    gc.color().draw(surface, Vector2f(it->pos));
  }
}

} // namespace pingus::particles

/* EOF */
