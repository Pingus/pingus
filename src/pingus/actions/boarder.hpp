// Pingus - A free Lemmings clone
// Copyright (C) 2000 Ingo Ruhnke <grumbel@gmail.com>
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

#ifndef HEADER_PINGUS_PINGUS_ACTIONS_BOARDER_HPP
#define HEADER_PINGUS_PINGUS_ACTIONS_BOARDER_HPP

#include "pingus/animation_clock.hpp"
#include "pingus/pingu_action.hpp"

namespace pingus::actions {

/** The Boarder action causes a pingu to use a skateboard to move
    forward. */
class Boarder : public PinguAction
{
private:
  float x_pos;
  float speed;
  DirectionalAnimationClock clock;
public:
  Boarder (Pingu* p);

  void snapshot(Snapshot& archive) override { archive(x_pos, speed, clock); }
  ActionName::Enum get_type() const override { return ActionName::BOARDER; }

  void  update() override;
  void get_look(PinguLook& look) const override;

private:
  bool on_ground();

  Boarder (Boarder const&);
  Boarder& operator= (Boarder const&);
};

} // namespace pingus::actions

#endif

/* EOF */
