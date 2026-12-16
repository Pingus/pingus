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

#ifndef HEADER_PINGUS_PINGUS_PINGU_ACTION_HPP
#define HEADER_PINGUS_PINGUS_PINGU_ACTION_HPP

#include <string_view>
#include <vector>

#include "math/vector2f.hpp"
#include "pingus/animation_clock.hpp"
#include "pingus/animation_set.hpp"
#include "pingus/action_name.hpp"
#include "util/snapshot.hpp"
#include "fwd.hpp"

namespace pingus {

enum ActionType
{
  INSTANT,
  WALL_TRIGGERED,
  FALL_TRIGGERED,
  COUNTDOWN_TRIGGERED
};

/** What a pingu doing an action looks like at the moment: animations of
    the owner's animation set (data/animsets/pingus/playerN.animset),
    drawn in order at the pingu's position */
struct PinguLook
{
  struct Layer
  {
    std::string_view animation;

    /** Frame to show. With frame_count set, the frame is a step of game
        timing that is mapped proportionally onto the animation's frames,
        so the art can have a different number of frames. */
    int frame = 0;
    int frame_count = 0;

    /** Added to the pingu's position and the animation's own offset */
    Vector2f offset = {};
  };

  std::vector<Layer> layers = {};

  void add(std::string_view animation, int frame, Vector2f offset = {})
  {
    layers.push_back(Layer{animation, frame, 0, offset});
  }

  /** Show the animation in sync with a game timing clock */
  void add(std::string_view animation, AnimationClock const& clock, Vector2f offset = {})
  {
    layers.push_back(Layer{animation, clock.frame(), clock.frame_count(), offset});
  }
};

/** This class provides an abstract interface for pingu actions. It is
    used to inherit classes which represent the actions, see actions/.
    An action holds game state only and describes its look through
    get_look(), it never touches sprites. */
class PinguAction
{
protected:
  /** A pointer to the pingu, which hold the action. */
  Pingu*      pingu;

public:
  PinguAction(Pingu* p);
  virtual ~PinguAction();

  /// Gives the PinguAction class access to the data of the Pingu.
  void set_pingu (Pingu*);

  /** Get the pixel from the colmap, relative to the pingu position.

      @param x x is relative to the direction, so 1 is the pixel
      infront of the pingu

      @param y 1 is up, -1 is down
  */
  int  rel_getpixel (int x, int y);

  /** Checks if this action allows to be overwritten with the given new action */
  virtual bool change_allowed (ActionName::Enum /* action */) { return true; }

  /** Perform one-time effects only when starting a new action. */
  virtual void on_start() {}

  /** Mutable action state. Recreate masks and other resources from the level. */
  virtual void snapshot(Snapshot& archive) = 0;

  /// The "AI" of the pingu.
  virtual void update() = 0;

  /** Describe what the pingu looks like right now */
  virtual void get_look(PinguLook& look) const = 0;

  /** The named animation of the pingu's animation set, for purely visual
      animation timing that follows the art */
  AnimationDef const& look_animation(std::string_view name) const;

  virtual Vector2f get_center_pos() const;

  /** The name of the action, this is used in the CaputreRectangle, so
      it can contain more than just the name */
  virtual std::string get_name() const;

  /// The type of the action
  virtual ActionName::Enum get_type() const =0;

  /** Return the character that is shown when a persitent action is
      activated in the CaptureRectangle. */
  virtual char get_persistent_char();

  /// Catch another pingu and act on it (see blocker.hxx)
  virtual bool  need_catch();

  ///
  virtual void  catch_pingu (Pingu*) { /* do nothing */}

  /// The time the action needs to get activated (see bomber.cxx)
  virtual int   activation_time() { return -1; }

  /** Return true if the pingu can be caught with the mouse and
      another action can be applied, false otherwise (exiter,
      splashed, etc.) */
  virtual bool catchable() { return true; }

  /// True if Pingu in specified position would bang its head if it were walking
  bool head_collision_on_walk (int x, int y);

  /// True if Pingu in specified position would have a collision if it were walking
  bool collision_on_walk (int x, int y);

  /** Move Pingu according to the forces applied to it */
  void move_with_forces();

public:
  static ActionType get_activation_mode(ActionName::Enum action_name);

private:
  PinguAction (PinguAction const&);
  PinguAction& operator= (PinguAction const&);
};

} // namespace pingus

#endif

/* EOF */
