// Pingus - A free Lemmings clone
// Copyright (C) 2007 Jason Green <jave27@gmail.com>,
//                    Ingo Ruhnke <grumbel@gmail.com>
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

#include "editor/viewport.hpp"

#include <functional>

#include <logmich/log.hpp>

#include "editor/editor_level.hpp"
#include "editor/editor_screen.hpp"
#include "editor/level_obj.hpp"
#include "editor/group_level_obj.hpp"
#include "engine/display/display.hpp"
#include "engine/gui/gui_manager.hpp"

namespace pingus::editor {

namespace {

int const keyboard_movement_distance = 32;

} // namespace

// Constructor
Viewport::Viewport(EditorScreen* e, Rect const& rect_)  :
  RectComponent(rect_),
  camera(),
  scene(Rect()),
  editor(e),
  autoscroll(false),
  mouse_world_pos(),
  mouse_screen_pos(),
  drag_world_pos(),
  drag_screen_pos(),
  selection(),
  highlighted_area(0,0,0,0),
  context_menu(),
  snap_to(false),
  current_action(NOTHING),
  m_background_colors(),
  m_background_colors_idx(12),
  selection_changed()
{
  update_layout();

  // Black to White
  m_background_colors.push_back(Color(  0,   0,   0));
  m_background_colors.push_back(Color( 64,  64,  64));
  m_background_colors.push_back(Color(128, 128, 128));
  m_background_colors.push_back(Color(255, 255, 255));
  // Rainbow
  m_background_colors.push_back(Color(255,   0,   0));
  m_background_colors.push_back(Color(255, 255,   0));
  m_background_colors.push_back(Color(255,   0, 255));
  m_background_colors.push_back(Color(  0, 255,   0));
  m_background_colors.push_back(Color(  0, 255, 255));
  m_background_colors.push_back(Color(  0,   0, 255));
  // Dimmed Rainbow
  m_background_colors.push_back(Color(128,   0,   0));
  m_background_colors.push_back(Color(128, 128,   0));
  m_background_colors.push_back(Color(128,   0, 128));
  m_background_colors.push_back(Color(  0, 128,   0));
  m_background_colors.push_back(Color(  0, 128, 128));
  m_background_colors.push_back(Color(  0,   0, 128));
}

// Destructor
Viewport::~Viewport ()
{
}

void
Viewport::update_pointer()
{
  mouse_screen_pos = editor->get_gui_manager()->get_pointer_pixels();
  mouse_world_pos = camera.world_at(mouse_screen_pos);
}

void
Viewport::on_secondary_button_press(int, int)
{
  update_pointer();

  if (current_action == NOTHING)
  {
    drag_screen_pos = mouse_screen_pos;
    current_action = SCROLLING;
  }
}

void
Viewport::on_secondary_button_release(int, int)
{
  update_pointer();

  if (current_action == SCROLLING)
    current_action = NOTHING;
}

// When someone right-clicks inside the viewport
void
Viewport::on_secondary_button_click(int, int)
{
  update_pointer();
}

// Select 1 or more LevelObjs, or drag them.
void
Viewport::on_primary_button_press(int, int)
{
  SDL_Keymod key_modifier = SDL_GetModState();

  update_pointer();

  if (current_action == NOTHING)
  {
    LevelObjPtr obj = editor->get_level()->object_at(mouse_world_pos.x(), mouse_world_pos.y());

    if (obj)
    {
      if (selection.find(obj) == selection.end())
      {
        // if the clicked on object isn't selected, select it and deselect the rest
        if (key_modifier & SDL_KMOD_SHIFT)
        {
          selection.insert(obj);
          selection_changed(selection);
        }
        else
        {
          clear_selection();
          selection.insert(obj);
          selection_changed(selection);
        }
      }
      else
      {
        if (key_modifier & SDL_KMOD_SHIFT)
        {
          // if object is already selected and shift is pressed remove
          // it from the selection
          selection.erase(obj);
          selection_changed(selection);
        }
      }

      for (auto it = selection.begin(); it != selection.end(); ++it)
      {
        (*it)->set_orig_pos((*it)->get_pos());
      }

      // Allow dragging of the currently selected objects
      current_action = DRAGGING;
      drag_world_pos = mouse_world_pos;
    }
    else
    {
      current_action = HIGHLIGHTING;
      highlighted_area = Rect(mouse_world_pos.x(),
                              mouse_world_pos.y(),
                              mouse_world_pos.x(),
                              mouse_world_pos.y());

      if (!(key_modifier & SDL_KMOD_LSHIFT) && !(key_modifier & SDL_KMOD_RSHIFT))
      {
        clear_selection();
        selection_changed(selection);
      }
    }
  }
}

void
Viewport::on_primary_button_release(int, int)
{
  update_pointer();

  if (current_action == HIGHLIGHTING)
  {
    geom::normalize(highlighted_area);
    for (auto it = get_objects()->begin(); it != get_objects()->end(); ++it)
    {
      if (geom::contains(highlighted_area, (*it)->get_rect()))
      {
        selection.insert(*it);
      }
    }
    selection_changed(selection);
  }
  else if (current_action == DRAGGING)
  {
    // Set the objects' positions for good
    for (auto it = get_objects()->begin(); it != get_objects()->end(); ++it)
    {
      (*it)->set_orig_pos((*it)->get_pos());
    }
    selection_changed(selection);
  }
  current_action = NOTHING;
}

void
Viewport::on_pointer_move(int, int)
{
  update_pointer();

  switch(current_action)
  {
    case HIGHLIGHTING:
      highlighted_area = Rect(highlighted_area.topleft(),
                              mouse_world_pos);
      break;

    case DRAGGING:
      {
        float new_x, new_y;

        for (auto it = selection.begin(); it != selection.end(); ++it)
        {
          Vector2f orig_pos((*it)->get_orig_pos());
          float x_offset = static_cast<float>(mouse_world_pos.x() - drag_world_pos.x());
          float y_offset = static_cast<float>(mouse_world_pos.y() - drag_world_pos.y());

          if (snap_to)
          {
            // FIXME: May need to adjust the snap-to offset here.
            new_x = static_cast<float>(static_cast<int>((x_offset + orig_pos.x()) / 10) * 10);
            new_y = static_cast<float>(static_cast<int>((y_offset + orig_pos.y()) / 10) * 10);
          }
          else
          {
            new_x = x_offset + orig_pos.x();
            new_y = y_offset + orig_pos.y();
          }
          (*it)->set_pos(Vector2f(new_x, new_y));
        }
        selection_changed(selection);
      }
      break;

    case SCROLLING:
      break;

    case NOTHING:
      break;
  }
}

void
Viewport::on_key_pressed(input::KeyboardEvent const& ev)
{
  switch(ev.keysym.sym)
  {
    case SDLK_Z:
      if (current_action == NOTHING && !(ev.keysym.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI | SDL_KMOD_ALT)))
      {
        if (ev.keysym.mod & SDL_KMOD_SHIFT)
          camera.fit();
        else
          camera.reset_zoom();
      }
      break;

    case SDLK_G:
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        ungroup_selection();
      }
      else
      {
        group_selection();
      }
      break;

    case SDLK_B:
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        if (m_background_colors_idx > 1)
        {
          m_background_colors_idx -= 1;
        }
        else
        {
          m_background_colors_idx = m_background_colors.size() - 1;
        }
      }
      else
      {
        if (m_background_colors_idx < m_background_colors.size()-1)
        {
          m_background_colors_idx += 1;
        }
        else
        {
          m_background_colors_idx = 0;
        }
      }
      break;

    case SDLK_A:
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        clear_selection();
        selection_changed(selection);
      }
      else
      {
        // FIXME: not quite a perfect way to find out if all objects
        // are selected
        if (selection.size() == get_objects()->size())
        {
          clear_selection();
          selection_changed(selection);
        }
        else
        {
          clear_selection();
          selection.insert(get_objects()->begin(), get_objects()->end());
          selection_changed(selection);
        }
      }
      break;

    case SDLK_PAGEUP:
    case SDLK_RIGHTBRACKET:
    case SDLK_W:
      if (ev.keysym.mod & SDL_KMOD_CTRL)
      {
        raise_objects_z_pos();
      }

      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        raise_objects_to_top();
      }
      else
      {
        raise_objects();
      }
      break;

    case SDLK_PAGEDOWN:
    case SDLK_LEFTBRACKET:
    case SDLK_S:
      if (ev.keysym.mod & SDL_KMOD_CTRL)
      {
        lower_objects_z_pos();
      }

      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        lower_objects_to_bottom();
      }
      else
      {
        lower_objects();
      }
      break;

    case SDLK_R:
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        rotate_270_selected_objects();
      }
      else
      {
        rotate_90_selected_objects();
      }
      break;

    case SDLK_DELETE:
    case SDLK_BACKSPACE:
      delete_selected_objects();
      break;

    case SDLK_D:
      duplicate_selected_objects();
      break;

    case SDLK_F:
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        vflip_selected_objects();
      }
      else
      {
        hflip_selected_objects();
      }
      break;

    case SDLK_V:
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        hflip_selected_objects();
      }
      else
      {
        vflip_selected_objects();
      }
      break;

    case SDLK_C: // dvorak-up
    case SDLK_I: // up
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        move_objects(Vector2i(0,-keyboard_movement_distance));
      }
      else
      {
        move_objects(Vector2i(0,-1));
      }
      break;

    case SDLK_T: // dvorak-down
    case SDLK_K: // down
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        move_objects(Vector2i(0, keyboard_movement_distance));
      }
      else
      {
        move_objects(Vector2i(0,1));
      }
      break;

    case SDLK_H: // dvorak-left
    case SDLK_J: // left
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        move_objects(Vector2i(-keyboard_movement_distance, 0));
      }
      else
      {
        move_objects(Vector2i(-1,0));
      }
      break;

    case SDLK_N: // dvorak-right
    case SDLK_L: // right
      if (ev.keysym.mod & SDL_KMOD_SHIFT)
      {
        move_objects(Vector2i(keyboard_movement_distance, 0));
      }
      else
      {
        move_objects(Vector2i(1,0));
      }
      break;

    case SDLK_EQUALS:
    case SDLK_PLUS:
      for (auto it = selection.begin(); it != selection.end(); ++it)
      {
        if ((*it)->has_property("repeat"))
        {
          (*it)->set("repeat", (*it)->get<int>("repeat") + 1);
        }
        else if ((*it)->has_property("height"))
        {
          (*it)->set("height", (*it)->get<int>("height") + 1);
        }
      }
      selection_changed(selection);
      break;

    case SDLK_MINUS:
      for (auto it = selection.begin(); it != selection.end(); ++it)
      {
        if ((*it)->has_property("repeat"))
        {
          if ((*it)->get<int>("repeat") > 1)
          {
            (*it)->set("repeat", (*it)->get<int>("repeat") - 1);
          }
        }
        else if ((*it)->has_property("height"))
        {
          if ((*it)->get<int>("height") > 1)
          {
            (*it)->set("height", (*it)->get<int>("height") - 1);
          }
        }
      }
      selection_changed(selection);
      break;

    default:
      log_debug("Viewport::on_key_pressed: {}", ev.keysym.sym);
      break;
  }
}

// Draws all of the objects in the viewport and the background (if any)
void
Viewport::draw(DrawingContext &gc)
{
  camera.begin(scene);
  auto& dc = scene.color();
  dc.fill_screen(m_background_colors[m_background_colors_idx]);

  // Center Cross
  {
    Size size = editor->get_level()->get_size();
    Vector2i center(size.width() / 2, size.height() / 2);

    dc.draw_line(center - geom::ioffset(16, 0),
                               center + geom::ioffset(16, 0), Color(155,155,155), 5000.0f);
    dc.draw_line(center - geom::ioffset(0, 16),
                               center + geom::ioffset(0, 16), Color(155,155,155), 5000.0f);
  }

  // Level border
  dc.draw_rect(Rect(geom::ipoint(0,0), editor->get_level()->get_size()), Color(255,255,255), 5000.0f);
  dc.draw_rect(geom::grow(Rect(geom::ipoint(0,0), editor->get_level()->get_size()), 1), Color(0,0,0), 5000.0f);

  // Safe area
  dc.draw_rect(geom::grow(Rect(geom::ipoint(0,0), editor->get_level()->get_size()), -100), Color(155,155,155), 5000.0f);

  // Draw the level objects
  for (auto it = get_objects()->begin(); it != get_objects()->end(); ++it)
  {
    (*it)->draw(dc);
  }
  for (auto it = get_objects()->begin(); it != get_objects()->end(); ++it)
  {
    if (selection.find(*it) != selection.end())
    {
      (*it)->draw_selection(dc);
    }
  }

  if (current_action == HIGHLIGHTING)
  {
    dc.draw_fillrect(highlighted_area, Color(155,200,255, 100), 1000.0f);
    dc.draw_rect(highlighted_area, Color(155,200,255), 1000.0f);
  }

  camera.draw(gc, scene, -150);
}

// Returns true if the viewport is at the x,y coordinate
bool
Viewport::is_at(int x, int y)
{
  return geom::contains(rect, geom::ipoint(x,y));
}

void
Viewport::update(float delta)
{
  if (current_action == SCROLLING)
  {
    auto const offset = drag_screen_pos - mouse_screen_pos;
    camera.pan(geom::ioffset(static_cast<int>(static_cast<float>(offset.x()) * 5.0f * delta),
                             static_cast<int>(static_cast<float>(offset.y()) * 5.0f * delta)));
  }

  if (autoscroll)
  {
    auto const area = camera.viewport();
    if (mouse_screen_pos.x() < area.left() + 10)
      camera.pan({5, 0});
    else if (area.right() - mouse_screen_pos.x() < 10)
      camera.pan({-5, 0});
    else if (mouse_screen_pos.y() < area.top() + 10)
      camera.pan({0, 5});
    else if (area.bottom() - mouse_screen_pos.y() < 10)
      camera.pan({0, -5});
  }
}

void
Viewport::refresh()
{
  camera.set_level(editor->get_level()->get_size(), 512);
}

void
Viewport::duplicate_selected_objects()
{
  Selection new_selection;
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    LevelObjPtr clone = (*i)->duplicate(Vector2i(32, 32));
    if (clone)
    {
      new_selection.insert(clone);
      get_objects()->push_back(clone);
    }
  }

  clear_selection();
  selection = new_selection;
  selection_changed(selection);
}

void
Viewport::delete_selected_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
    (*i)->remove();

  (*get_objects()).erase(std::remove_if((*get_objects()).begin(), (*get_objects()).end(),
                                        std::bind(&LevelObj::is_removed, std::placeholders::_1)),
                         (*get_objects()).end());

  selection.clear();
  selection_changed(selection);
}

void
Viewport::hflip_selected_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    (*i)->set_modifier(ResourceModifier::horizontal_flip((*i)->get_modifier()));
  }
}

void
Viewport::vflip_selected_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    (*i)->set_modifier(ResourceModifier::vertical_flip((*i)->get_modifier()));
  }
}

void
Viewport::rotate_90_selected_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    (*i)->set_modifier(ResourceModifier::rotate_90((*i)->get_modifier()));
  }
}

void
Viewport::rotate_270_selected_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    (*i)->set_modifier(ResourceModifier::rotate_270((*i)->get_modifier()));
  }
}

void
Viewport::on_mouse_wheel(float, float y)
{
  if (current_action == NOTHING)
    camera.zoom_at(editor->get_gui_manager()->get_pointer_pixels(), y);
}

void
Viewport::on_pinch(pingus::input::PinchEvent const& ev)
{
  if (!ev.active)
    return;
  // A pinch is not a selection stroke, an object drag, or a scroll band.
  if (current_action != NOTHING)
    current_action = NOTHING;
  camera.pinch(ev.scale, ev.x, ev.y, ev.dx, ev.dy);
}

Vector2i
Viewport::pointer_world_pos() const
{
  return camera.world_at(editor->get_gui_manager()->get_pointer_pixels());
}

void
Viewport::raise_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    editor->get_level()->raise_object(*i);
  }
}

void
Viewport::lower_objects()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    editor->get_level()->lower_object(*i);
  }
}

void
Viewport::raise_objects_to_top()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
    editor->get_level()->raise_object_to_top(*i);
}

void
Viewport::lower_objects_to_bottom()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
    editor->get_level()->lower_object_to_bottom(*i);
}

void
Viewport::raise_objects_z_pos()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    (*i)->set_z_index((*i)->z_index() + 10.0f);
  }
  selection_changed(selection);
}

void
Viewport::lower_objects_z_pos()
{
  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    (*i)->set_z_index((*i)->z_index() - 10.0f);
  }
  selection_changed(selection);
}

void
Viewport::group_selection()
{
  // only group two or more objects
  if (selection.size() > 1)
  {
    log_info("grouping selection");

    std::shared_ptr<GroupLevelObj> group(new GroupLevelObj);
    // iterating over all objects instead of the selection, as that
    // way the relative object order is preserved
    for(auto i = get_objects()->begin(); i != get_objects()->end();)
    {
      // object is member of selection, so add it
      if (selection.find(*i) != selection.end())
      {
        group->add_child(*i);

        // FIXME: ugly, refactor EditorLevel to have some more operations
        // for manipulating the level to avoid this hackery
        i = get_objects()->erase(i);
      }
      else
      {
        ++i;
      }
    }

    // FIXME: could make better guesses on where to insert the group
    // instead of just adding it to the top
    editor->get_level()->add_object(group);

    selection.clear();
    selection.insert(group);
    selection_changed(selection);
  }
}

void
Viewport::ungroup_selection()
{
  log_info("ungrouping selection");
  Selection new_selection;

  for(auto i = selection.begin(); i != selection.end(); ++i)
  {
    std::shared_ptr<GroupLevelObj> group = std::dynamic_pointer_cast<GroupLevelObj>(*i);
    if (group)
    {
      auto group_it = std::find(get_objects()->begin(), get_objects()->end(), group);
      assert(group_it != get_objects()->end());

      for(auto j = group->get_objects().begin(); j != group->get_objects().end(); ++j)
      {
        get_objects()->insert(group_it, *j);
        new_selection.insert(*j);
      }

      // remove the old group object
      group->get_objects().clear();
      get_objects()->erase(group_it);
    }
  }

  selection = new_selection;
  selection_changed(selection);
}

void
Viewport::update_layout()
{
  camera.resize(Display::get_ui_scale().to_pixels(rect));
}

void
Viewport::clear_selection()
{
  selection.clear();
}

void
Viewport::move_objects(Vector2i const& offset)
{
  for (auto it = selection.begin(); it != selection.end(); ++it)
  {
    Vector2f p = (*it)->get_pos();
    (*it)->set_pos(Vector2f(p.x() + static_cast<float>(offset.x()),
                            p.y() + static_cast<float>(offset.y())));
  }
  selection_changed(selection);
}

void
Viewport::set_scroll_pos(Vector2i const& pos)
{
  camera.center_on(pos);
}

EditorLevel::Objects*
Viewport::get_objects()
{
  return editor->get_level()->get_objects();
}

} // namespace pingus::editor

/* EOF */
