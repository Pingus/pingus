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

#ifndef HEADER_PINGUS_PINGUS_ACTIONS_FALLER_HPP
#define HEADER_PINGUS_PINGUS_ACTIONS_FALLER_HPP

#include "pingus/animation_clock.hpp"
#include "pingus/pingu_action.hpp"

namespace pingus::actions {

class Faller : public PinguAction
{
private:
  DirectionalAnimationClock faller_clock;
  DirectionalAnimationClock tumbler_clock;

public:
  Faller(Pingu*);
  ~Faller() override;

  void  update() override;
  void get_look(PinguLook& look) const override;

  bool change_allowed (ActionName::Enum new_action) override;

  void snapshot(Snapshot& archive) override { archive(faller_clock, tumbler_clock); }
  ActionName::Enum get_type() const override { return ActionName::FALLER; }
  bool is_tumbling() const;

private:
  void land_at_step();

  Faller (Faller const&);
  Faller& operator= (Faller const&);
};

} // namespace pingus::actions

#endif

/* EOF */
