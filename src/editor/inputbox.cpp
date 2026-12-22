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

#include "editor/inputbox.hpp"

#include <logmich/log.hpp>

#include "engine/display/drawing_context.hpp"
#include "pingus/fonts.hpp"

namespace pingus::editor {

Inputbox::Inputbox() :
  m_text(),
  m_faulty_input(false),
  on_change(),
  on_enter()
{
}

Inputbox::Inputbox(Rect const& rect_) :
  RectComponent(rect_),
  m_text(),
  m_faulty_input(false),
  on_change(),
  on_enter()
{
}

void
Inputbox::draw(DrawingContext& gc)
{
  Color const bg_color = m_faulty_input ? Color(255, 128, 128) : Color(255, 255, 255);

  gc.draw_fillrect(rect, bg_color);
  gc.draw_rect(rect, has_focus() ? Color(255,128,0) : Color(0,0,0));

  // Pasted text can be longer than the box.
  int const height = pingus::fonts::editor.get_height();
  gc.print_fitted(pingus::fonts::editor, geom::origin::TOP_LEFT,
                  {rect.left() + 5, rect.top() + rect.height()/2 - height/2},
                  {rect.width() - 10, height}, m_text);
}

void
Inputbox::set_text(std::string const& text)
{
  m_text = text;
}

void
Inputbox::on_key_pressed(input::KeyboardEvent const& ev)
{
  if (ev.keysym.sym == SDLK_BACKSPACE) // backspace
  {
    if (!m_text.empty())
    {
      // SDL delivers UTF-8. Remove the entire last code point.
      auto pos = m_text.size() - 1;
      while (pos > 0 && (static_cast<unsigned char>(m_text[pos]) & 0xc0) == 0x80)
        --pos;
      m_text.erase(pos);
      try {
        on_change(m_text);
        m_faulty_input = false;
      } catch(std::exception const& err) {
        m_faulty_input = true;
        log_debug(err.what());
      }
    }
  }
  else if (ev.keysym.sym == SDLK_V && (ev.keysym.mod & SDL_KMOD_CTRL))
  {
    if (char* clipboard = SDL_GetClipboardText())
    {
      std::string text(clipboard);
      SDL_free(clipboard);
      std::erase_if(text, [](unsigned char c) { return c < 0x20 || c == 0x7f; });
      insert(text);
    }
  }
  else if (ev.keysym.sym == SDLK_RETURN) // enter
  {
    try {
      on_change(m_text);
      on_enter(m_text);
      m_faulty_input = false;
    } catch(std::exception const& err) {
      m_faulty_input = true;
      log_debug(err.what());
    }
  }
}

void
Inputbox::on_text_input(input::TextInputEvent const& ev)
{
  insert(ev.text);
}

void
Inputbox::insert(std::string_view text)
{
  m_text += text;
  try {
    on_change(m_text);
    m_faulty_input = false;
  } catch(std::exception const& err) {
    m_faulty_input = true;
    log_debug(err.what());
  }
}

} // namespace pingus::editor

/* EOF */
