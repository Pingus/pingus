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

#include "pingus/string_format.hpp"

#include <strut/utf8.hpp>

#include "engine/display/font.hpp"

namespace pingus {

std::string
StringFormat::break_line(std::string const& text, int width, Font const& font)
{
  std::string result;
  std::string line;
  bool space = false;
  auto const flush = [&] {
    space = false;
    result += line;
    result += '\n';
    line.clear();
  };

  // Measure whole candidate lines so kerning across tokens is included.
  // Only split a word when it cannot fit on an empty line.
  auto const append = [&](std::string const& word) {
    if (word.empty()) return;
    if (!line.empty())
    {
      std::string const candidate = line + (space ? " " : "") + word;
      if (font.get_width(candidate) <= static_cast<float>(width))
      {
        line = candidate;
        space = false;
        return;
      }
      flush();
    }
    if (font.get_width(word) <= static_cast<float>(width))
    {
      line += word;
      return;
    }

    strut::utf8::iterator c(word);
    while (c.next())
    {
      auto const glyph = strut::utf8::substr(c, c + 1);
      if (!line.empty() && font.get_width(line + glyph) > static_cast<float>(width))
        flush();
      line += glyph;
    }
  };

  size_t start = 0;
  strut::utf8::iterator it(text);
  while (it.next())
  {
    if (*it == '\n' || *it == ' ')
    {
      append(text.substr(start, it.get_index() - start));
      if (*it == '\n') flush();
      else if (!line.empty()) space = true;
      start = it.get_index() + 1;
    }
    else if (strut::utf8::is_linebreak_character(*it))
    {
      auto const end = (it + 1).get_index();
      append(text.substr(start, end - start));
      start = end;
    }
  }
  append(text.substr(start));
  result += line;
  return result;
}

} // namespace pingus

/* EOF */
