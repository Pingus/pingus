// SPDX-FileCopyrightText: 2007–2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/screens/level_menu.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <functional>
#include <stdexcept>
#include <utility>

#include <logmich/log.hpp>

#include "engine/display/display.hpp"
#include "engine/display/surface.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/gui/list_scroll.hpp"
#include "engine/gui/surface_button.hpp"
#include "engine/screen/screen_manager.hpp"
#include "engine/sound/sound.hpp"
#include "math/random.hpp"
#include "pingus/fonts.hpp"
#include "pingus/gettext.h"
#include "pingus/globals.hpp"
#include "pingus/screens/start_screen.hpp"
#include "util/system.hpp"

namespace pingus {

class LevelMenuAbortButton : public pingus::gui::SurfaceButton
{
private:
  LevelMenu* parent;

public:
  LevelMenuAbortButton(LevelMenu* p, int x, int y)
    : pingus::gui::SurfaceButton(x, y,
                         "core/start/back",
                         "core/start/back_clicked",
                         "core/start/back_hover"),
      parent(p)
  {
  }

  void draw(DrawingContext& gc) override {
    SurfaceButton::draw(gc);
    gc.print_center(pingus::fonts::chalk_normal, Vector2i(x_pos + 55, y_pos), _("Back"));
  }

  void on_click() override {
    parent->on_escape_press();
  }

  void on_pointer_enter() override
  {
    SurfaceButton::on_pointer_enter();
    pingus::sound::PingusSound::play_sound ("tick");
  }

private:
  LevelMenuAbortButton(LevelMenuAbortButton const&);
  LevelMenuAbortButton & operator=(LevelMenuAbortButton const&);
};

class LevelScrollButton : public pingus::gui::SurfaceButton
{
private:
  std::function<void(void)> callback;

public:
  LevelScrollButton(int x, int y, std::string const& str, std::function<void (void)> callback_)
    : pingus::gui::SurfaceButton(x, y,
                         str,
                         str + "_pressed",
                         str + "_hover"),
      callback(std::move(callback_))
  {
  }

  void on_click() override {
    callback();
  }

  void on_pointer_enter() override
  {
    SurfaceButton::on_pointer_enter();
    pingus::sound::PingusSound::play_sound("tick");
  }

private:
  LevelScrollButton(LevelScrollButton const&);
  LevelScrollButton & operator=(LevelScrollButton const&);
};

namespace {

// Draw at the final logical height so the chalk grain and stroke width
// stay the same for short and long lists. Both thumb colors use the same
// seed so the outline doesn't shift on hover.
Sprite make_chalk_frame(int height, Color chalk, bool grip)
{
  constexpr int width = 28;
  Surface surface(width, height);
  if (!surface)
    throw std::runtime_error(std::format("Cannot create scrollbar surface: {}", SDL_GetError()));

  Random random;
  float drift = 0.0f;
  for (int y = 0; y < height; ++y)
  {
    drift = 0.94f * drift + 0.45f * (random.next_float() - 0.5f);
    auto* pixel = surface.get_data() + y * surface.get_pitch();
    for (int x = 0; x < width; ++x, pixel += 4)
    {
      float const u = static_cast<float>(x) + 0.5f - width / 2 - drift;
      float const v = static_cast<float>(y) + 0.5f - 0.08f * u;
      float const edge = std::min({10.0f - std::abs(u), v - 2.0f, static_cast<float>(height) - 2.0f - v});
      float stroke = (grip ? 2.5f : 1.6f) - std::abs(edge);
      if (grip && height >= 24 && std::abs(u) < 5.5f)
      {
        float const mid = v - 0.5f * static_cast<float>(height);
        for (float offset : {-5.0f, 0.0f, 5.0f})
          stroke = std::max(stroke, 1.65f - std::abs(mid - offset));
      }

      float const grain = random.next_float();
      float const coverage = std::clamp(stroke + grain * 1.4f - 0.65f, 0.0f, 1.0f);
      pixel[0] = chalk.r;
      pixel[1] = chalk.g;
      pixel[2] = chalk.b;
      pixel[3] = static_cast<uint8_t>(chalk.a * coverage * (0.75f + grain * 0.25f));
    }
  }
  return Sprite(surface);
}

} // namespace

class LevelList : public gui::RectComponent
{
private:
  static constexpr int arrow_height = 48;
  static constexpr int track_margin = arrow_height + 8;
  geom::ipoint pointer{-1, -1};
  Sprite rail;
  Sprite thumb;
  Sprite thumb_hover;

protected:
  int const item_height;
  Rect const list_rect;
  Rect const track;
  gui::ListScroll scroll;

  LevelList(int left, int top, int height, int visible) :
    item_height(height),
    list_rect(left, top, 590, top + visible * height),
    track(620, top + track_margin, 656, list_rect.bottom() - track_margin),
    scroll(visible, track.height())
  {}

  virtual void draw_list(DrawingContext& gc) = 0;
  virtual void select(int index) = 0;

  void reset_list(int count)
  {
    scroll.reset(count);
    if (!scroll.scrollable()) return;

    if (!rail)
      rail = make_chalk_frame(track.height(), Color(255, 255, 255, 115), false);
    if (!thumb || thumb.get_height() != scroll.thumb_height())
    {
      thumb = make_chalk_frame(scroll.thumb_height(), Color(255, 255, 255), true);
      thumb_hover = make_chalk_frame(scroll.thumb_height(), Color(255, 255, 0), true);
    }
  }

  int hovered_index() const
  {
    if (scroll.dragging() || !geom::contains(list_rect, pointer)) return -1;
    int const index = scroll.first() + (pointer.y() - list_rect.top()) / item_height;
    return index < scroll.end() ? index : -1;
  }

public:
  void scroll_by(int rows) { scroll.scroll(rows); }
  void wheel(float delta) { scroll.wheel(delta); }

  void position_arrows(gui::SurfaceButton& up, gui::SurfaceButton& down) const
  {
    if (scroll.scrollable())
    {
      up.set_pos(rect.left() + track.left(), rect.top() + list_rect.top());
      down.set_pos(rect.left() + track.left(), rect.top() + list_rect.bottom() - arrow_height);
      up.show();
      down.show();
    }
    else
    {
      up.hide();
      down.hide();
    }
  }

  void draw(DrawingContext& gc) override
  {
    gc.push_modelview();
    gc.translate(rect.left(), rect.top());
    draw_list(gc);

    if (scroll.scrollable())
    {
      int const x = track.left() + (track.width() - rail.get_width()) / 2;
      int const top = track.top() + scroll.thumb_top();
      int const bottom = top + scroll.thumb_height();
      bool const hovered = geom::contains(track, pointer) && pointer.y() >= top && pointer.y() < bottom;
      gc.draw(rail, Vector2i(x, track.top()));
      gc.draw(hovered || scroll.dragging() ? thumb_hover : thumb, Vector2i(x, top));
    }
    gc.pop_modelview();
  }

  void on_pointer_leave() override
  {
    pointer = geom::ipoint(-1, -1);
  }

  void on_pointer_move(int x, int y) override
  {
    pointer = geom::ipoint(x - rect.left(), y - rect.top());
    if (scroll.dragging())
      scroll.drag(pointer.y() - track.top());
  }

  void cancel_drag() override { scroll.release(); }
  void on_primary_button_press(int x, int y) override
  {
    on_pointer_move(x, y);
    if (geom::contains(track, pointer))
      scroll.press(pointer.y() - track.top());
    else if (int const index = hovered_index(); index >= 0)
      select(index);
  }

  void on_primary_button_release(int x, int y) override
  {
    scroll.release();
    on_pointer_move(x, y);
  }
};

class LevelsetSelector : public LevelList
{
private:
  LevelMenu* level_menu;
  std::vector<std::unique_ptr<Levelset>> levelsets;
  Sprite marker;

public:
  explicit LevelsetSelector(LevelMenu* menu) :
    LevelList(30, 70, 95, 4),
    level_menu(menu),
    levelsets(),
    marker("core/menu/marker")
  {
    auto directory = Pathname("levelsets", Pathname::DATA_PATH).opendir(".levelset");
    for(auto i = directory.begin(); i != directory.end(); ++i)
    {
      try
      {
        std::unique_ptr<Levelset> levelset = Levelset::from_file(*i);
        if (!levelset->get_developer_only() || globals::developer_mode)
        {
          levelsets.push_back(std::move(levelset));
        }
      }
      catch(std::exception const& err)
      {
        log_error("{}", err.what());
      }
    }

    if (globals::developer_mode)
    {
      levelsets.push_back(Levelset::from_directory(_("Under Construction"),
                                                   _("Untested, unpolished and broken levels"),
                                                   "levelsets/underconstruction",
                                                   Pathname("levels", Pathname::DATA_PATH)));
    }

    std::sort(levelsets.begin(), levelsets.end(),
              [](auto const& lhs, auto const& rhs) {
                return lhs->get_priority() > rhs->get_priority();
              });
    reset_list(static_cast<int>(levelsets.size()));
  }

  void draw_list(DrawingContext& gc) override
  {
    gc.print_center(pingus::fonts::chalk_large, Vector2i(rect.width()/2, 10), _("Levelsets"));

    int const hovered = hovered_index();
    int y = list_rect.top();
    for (int i = scroll.first(); i < scroll.end(); ++i)
    {
      Levelset* levelset = levelsets[static_cast<size_t>(i)].get();

      if (i == hovered)
        gc.draw(marker, Vector2i(15, y - 5));

      gc.draw(levelset->get_image(), Vector2i(list_rect.left() + 10, y));

      gc.print_left(pingus::fonts::chalk_normal, Vector2i(list_rect.left() + 105, 15 + y), _(levelset->get_title()));
      gc.print_left(pingus::fonts::chalk_small,  Vector2i(list_rect.left() + 105, 40 + y), _(levelset->get_description()));

      gc.print_right(pingus::fonts::chalk_normal, Vector2i(list_rect.right(), 15 + y), std::format("{} {}%", _("Solved:"), levelset->get_completion()));
      gc.print_right(pingus::fonts::chalk_small,  Vector2i(list_rect.right(), 40 + y), std::format("{} {}", levelset->get_level_count(), _("levels")));

      y += item_height;
    }
  }

  void select(int index) override
  {
    level_menu->set_levelset(levelsets[static_cast<size_t>(index)].get());
  }
};

class LevelSelector : public LevelList
{
private:
  Sprite marker;
  Sprite m_checkbox_marked;
  Sprite m_checkbox_locked;
  Sprite m_checkbox;

  Levelset* levelset = nullptr;

public:
  LevelSelector() :
    LevelList(50, 112, 32, 10),
    marker("core/menu/marker2"),
    m_checkbox_marked("core/menu/checkbox_marked_small"),
    m_checkbox_locked("core/menu/locked_small"),
    m_checkbox("core/menu/checkbox_small")
  {}

  void draw_list(DrawingContext& gc) override
  {
    Sprite sprite = levelset->get_image();
    gc.draw(sprite, Vector2i(rect.width()/2 - sprite.get_width()/2 - 275, 15));
    gc.draw(sprite, Vector2i(rect.width()/2 - sprite.get_width()/2 + 275, 15));

    gc.print_center(pingus::fonts::chalk_large, Vector2i(rect.width()/2, 10), _(levelset->get_title()));
    gc.print_center(pingus::fonts::chalk_normal,  Vector2i(rect.width()/2, 62), _(levelset->get_description()));

    levelset->refresh();
    int const hovered = hovered_index();
    int y = list_rect.top();
    for (int i = scroll.first(); i < scroll.end(); ++i)
    {
      auto const* level = levelset->get_level(i);
      if (level->accessible && i == hovered)
      {
        gc.draw(marker, Vector2i(20, y));
      }

      gc.print_left(pingus::fonts::chalk_normal, Vector2i(list_rect.left() + 40, y + 4),
                    globals::developer_mode ? level->plf.get_resname() : _(level->plf.get_levelname()));

      Sprite const& icon = !level->accessible ? m_checkbox_locked :
                           level->finished ? m_checkbox_marked : m_checkbox;
      gc.draw(icon, Vector2i(list_rect.left(), y));
      y += item_height;
    }
  }

  void set_levelset(Levelset* levelset_)
  {
    levelset = levelset_;
    reset_list(levelset->get_level_count());
  }

  void select(int index) override
  {
    auto const* level = levelset->get_level(index);
    if (level->accessible)
      ScreenManager::instance()->push_screen(std::make_shared<StartScreen>(level->plf));
  }
};

LevelMenu::LevelMenu() :
  background("core/menu/wood"),
  blackboard("core/menu/blackboard"),
  level_selector(),
  levelset_selector(),
  abort_button(),
  next_button(),
  prev_button()
{
  levelset_selector = gui_manager->create<LevelsetSelector>(this);
  level_selector = gui_manager->create<LevelSelector>();

  prev_button = gui_manager->create<LevelScrollButton>(0, 0, "core/menu/arrow_up",
                                                       [this] { on_action_up_press(); });
  next_button = gui_manager->create<LevelScrollButton>(0, 0, "core/menu/arrow_down",
                                                       [this] { on_action_down_press(); });
  abort_button = gui_manager->create<LevelMenuAbortButton>(this, 0, 0);

  level_selector->hide();
  resize(Display::get_size());
}

LevelMenu::~LevelMenu()
{
}

void
LevelMenu::draw_background(DrawingContext& gc)
{
  // Paint the background wood panel
  for(int y = 0; y < gc.get_height(); y += background.get_height())
    for(int x = 0; x < gc.get_width(); x += background.get_width())
      gc.draw(background, Vector2i(x, y));

  gc.draw(blackboard, Vector2i(gc.get_width()/2, gc.get_height()/2));
}

void
LevelMenu::on_escape_press()
{
  if (level_selector->is_visible())
  {
    set_levelset(nullptr);
  }
  else
  {
    ScreenManager::instance()->pop_screen();
  }
}

LevelList&
LevelMenu::active_list() const
{
  if (level_selector->is_visible())
    return *level_selector;
  return *levelset_selector;
}

void
LevelMenu::on_action_up_press()
{
  active_list().scroll_by(-1);
}

void
LevelMenu::on_action_down_press()
{
  active_list().scroll_by(1);
}

void
LevelMenu::on_mouse_wheel(float, float y)
{
  active_list().wheel(y);
}

void
LevelMenu::set_levelset(Levelset* levelset)
{
  if (levelset)
  {
    level_selector->set_levelset(levelset);
    levelset_selector->hide();
    level_selector->show();
  }
  else
  {
    levelset_selector->show();
    level_selector->hide();
  }
  update_list_layout();
}

void
LevelMenu::resize(Size const& size_)
{
  GUIScreen::resize(size_);

  Rect const panel(geom::ipoint(size.width()/2 - 340, size.height()/2 - 250), Size(680, 500));
  levelset_selector->set_rect(panel);
  level_selector->set_rect(panel);
  abort_button->set_pos(size.width() /2 - 300,
                        size.height()/2 + 200);
  update_list_layout();
}

void
LevelMenu::update_list_layout()
{
  auto& list = active_list();
  list.position_arrows(*prev_button, *next_button);
  auto const pointer = Display::get_ui_scale().to_logical(gui_manager->get_pointer_pixels());
  list.on_pointer_move(pointer.x(), pointer.y());
}

} // namespace pingus

/* EOF */
