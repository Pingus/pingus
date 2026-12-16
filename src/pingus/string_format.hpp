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

#ifndef HEADER_PINGUS_PINGUS_STRING_FORMAT_HPP
#define HEADER_PINGUS_PINGUS_STRING_FORMAT_HPP

#include <string>

namespace pingus {

class Font;

class StringFormat
{
public:
  /** Wrap to the measured width, preserving explicit line breaks.
      Split oversized words only at UTF-8 character boundaries. */
  static std::string break_line(std::string const& text, int width, Font const& font);
};

} // namespace pingus

#endif

/* EOF */
