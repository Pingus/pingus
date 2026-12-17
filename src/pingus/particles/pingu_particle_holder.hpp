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

#ifndef HEADER_PINGUS_PINGUS_PARTICLES_PINGU_PARTICLE_HOLDER_HPP
#define HEADER_PINGUS_PINGUS_PARTICLES_PINGU_PARTICLE_HOLDER_HPP

#include <vector>

#include "engine/display/sprite.hpp"
#include "math/color.hpp"
#include "math/vector2f.hpp"

class SceneContext;

namespace pingus {
class Random;
class Snapshot;
class SceneContext;
class World;
} // namespace pingus

namespace pingus::particles {

class PinguParticleHolder
{
private:
  World* world;

  struct PinguParticle {
    int  livetime;
    bool use_frame2;
    /// The current position of the particle
    glm::vec2 pos;

    /// The velocity of the particle
    glm::vec2 velocity;

    PinguParticle() = default;
    PinguParticle (int x, int y, Random& rng);
  };

  static constexpr int chip_lifetime = 14;
  static constexpr int dig_sound_interval = 8;

  struct Chip {
    glm::vec2 pos;
    glm::vec2 velocity;
    Color color;
    int life;
  };

private:
  Sprite surface;
  std::vector<PinguParticle> particles;
  std::vector<Chip> chips = {};
  int pick_sound_delay = 0;
  int drill_sound_delay = 0;
  int bash_sound_delay = 0;

public:
  explicit PinguParticleHolder(World& world);

  void snapshot(Snapshot& archive);
  void snapshot_dig_effects(Snapshot& archive);
  void add_particle (int x, int y);

  /** Sample the ground before the cut. Direction is zero for a vertical drill. */
  void add_dig_effect(int x, int y, int direction);
  void add_bash_effect(int x, int y, int direction);

  /// Let the particle move
  void update();

  /// Draw the particle with the correct zoom resize
  void draw (SceneContext& gc);

private:
  PinguParticleHolder (PinguParticleHolder const&);
  PinguParticleHolder& operator= (PinguParticleHolder const&);
};

} // namespace pingus::particles

#endif

/* EOF */
