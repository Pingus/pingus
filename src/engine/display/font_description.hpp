// Pingus - A free Lemmings clone
// Copyright (C) 2005 Ingo Ruhnke <grumbel@gmail.com>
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

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_FONT_DESCRIPTION_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_FONT_DESCRIPTION_HPP

#include <vector>

#include <geom/rect.hpp>
#include <prio/fwd.hpp>

#include "math/color.hpp"
#include "util/pathname.hpp"

namespace pingus {

class GlyphDescription
{
public:
  int      image;
  uint32_t unicode;
  geom::ipoint offset;
  int      advance;
  geom::irect     rect;

  GlyphDescription();
  GlyphDescription(prio::ReaderMapping const& reader);
};

class GlyphImageDescription
{
public:
  /** Image file from which the basic surface is loaded */
  Pathname pathname;

  /** Characters in the font image */
  std::vector<GlyphDescription> glyphs;

  GlyphImageDescription() :
    pathname(),
    glyphs()
  {}
};

class FontDescription
{
public:
  Pathname pathname;

  /** Optional TrueType face, with bitmap images as fallbacks. */
  Pathname truetype;
  Color color{255, 255, 255};
  bool outline = false;

  /** Space between two characters, given in pixel */
  float char_spacing;

  /** Spacing between lines, given in multiples of \a size */
  float vertical_spacing;

  /** Vertical height of the font */
  int size;

  /** Adjustment to the baseline at the bottom of the em, in pixels. */
  int baseline_offset = 0;

  std::vector<GlyphImageDescription> images;

  FontDescription(Pathname const& filename);
};

} // namespace pingus

#endif

/* EOF */
