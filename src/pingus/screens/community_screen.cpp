// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/screens/community_screen.hpp"

#include <algorithm>
#include <format>

#include <SDL3/SDL.h>

#include "editor/inputbox.hpp"
#include "engine/display/display.hpp"
#include "engine/display/surface.hpp"
#include "engine/gui/gui_manager.hpp"
#include "engine/screen/screen_manager.hpp"
#include "pingus/components/chalk_button.hpp"
#include "pingus/components/level_list.hpp"
#include "pingus/fonts.hpp"
#include "pingus/gettext.h"
#include "pingus/plf_res_mgr.hpp"
#include "pingus/screens/start_screen.hpp"
#include "pingus/string_format.hpp"
#include "util/pathname.hpp"
#include "util/system.hpp"

namespace pingus {

namespace {

struct Difficulty
{
  char const* id;
  TranslatableString label;
};

std::array<Difficulty, 4> const difficulties{{
  {"easy", N_("Easy")},
  {"medium", N_("Medium")},
  {"hard", N_("Hard")},
  {"expert", N_("Expert")}
}};

std::string difficulty_label(std::string const& id)
{
  for (auto const& difficulty : difficulties)
    if (id == difficulty.id)
      return difficulty.label.translate();
  return id;
}

/** Enough of a public key to tell publishers apart in a list. */
std::string shorten(std::string const& npub)
{
  return npub.size() > 20 ? npub.substr(0, 12) + "..." + npub.substr(npub.size() - 5) : npub;
}

std::string text_of(ReaderMapping const& mapping, char const* key)
{
  return mapping.must_get<std::string>(key);
}

template<typename Function>
void for_each(ReaderMapping const& mapping, char const* key, Function function)
{
  ReaderCollection collection;
  if (mapping.read(key, collection))
    for (auto const& object : collection.get_objects())
      function(object.get_mapping());
}

Rect const list_area(0, 0, 680, 500);
Rect const field_area(50, 106, 440, 134);

} // namespace

class CommunityList : public LevelList
{
public:
  struct Row
  {
    std::string left;
    std::string right;
    std::function<void ()> action;
    bool marked = false;
  };

  CommunityList() :
    LevelList(50, 144, 32, 8),
    m_marker("core/menu/marker2"),
    m_rows()
  {}

  void set_rows(std::vector<Row> rows)
  {
    m_rows = std::move(rows);
    reset_list(static_cast<int>(m_rows.size()));
  }

  // The list covers the whole blackboard. Leave the rest to the buttons.
  bool is_at(int x, int y) override
  {
    geom::ipoint const pos(x - rect.left(), y - rect.top());
    return geom::contains(list_rect, pos) || (scroll.scrollable() && geom::contains(track, pos));
  }

  void draw_list(DrawingContext& gc) override
  {
    int const hovered = hovered_index();
    int y = list_rect.top();
    for (int i = scroll.first(); i < scroll.end(); ++i, y += item_height)
    {
      auto const& row = m_rows[static_cast<size_t>(i)];
      if (i == hovered)
        gc.draw(m_marker, Vector2i(20, y));
      if (row.marked)
        gc.draw_rect(Rect(list_rect.left(), y + 1, list_rect.right(), y + item_height - 1), Color(255, 255, 0));
      int const height = fonts::chalk_normal.get_height();
      gc.print_fitted(fonts::chalk_normal, geom::origin::TOP_LEFT, {list_rect.left() + 10, y + 4},
                      {310, height}, row.left);
      gc.print_fitted(fonts::chalk_small, geom::origin::TOP_RIGHT, {list_rect.right() - 10, y + 7},
                      {200, height}, row.right);
    }
  }

  void select(int index) override
  {
    // The action can replace all rows.
    auto const action = m_rows[static_cast<size_t>(index)].action;
    action();
  }

private:
  Sprite m_marker;
  std::vector<Row> m_rows;
};

CommunityScreen::CommunityScreen() :
  m_client(),
  m_wood("core/menu/wood"),
  m_blackboard("core/menu/blackboard"),
  m_status(),
  m_identities(),
  m_active_identity(),
  m_groups(),
  m_group(),
  m_levels(),
  m_level(),
  m_preview(),
  m_drafts(),
  m_draft(),
  m_layout(),
  m_list(gui_manager->create<CommunityList>()),
  m_input(gui_manager->create<editor::Inputbox>()),
  m_input_button(gui_manager->create<ChalkButton>()),
  m_back_button(gui_manager->create<ChalkButton>()),
  m_tabs(),
  m_actions()
{
  place(*m_list, list_area);
  place(*m_input, field_area);
  place(*m_input_button, Rect(450, 106, 630, 134));
  place(*m_back_button, Rect(50, 452, 150, 482));
  int x = 50;
  for (auto& tab : m_tabs)
  {
    tab = gui_manager->create<ChalkButton>();
    place(*tab, Rect(x, 62, x + 136, 92));
    x += 148;
  }
  x = 50;
  for (auto& action : m_actions)
  {
    action = gui_manager->create<ChalkButton>();
    place(*action, Rect(x, 410, x + 184, 440));
    x += 198;
  }

  m_input->on_enter.connect([this](std::string const&) {
    if (m_page == Page::GROUPS)
      find_groups();
    else
      add_identity(false);
  });

  resize(Display::get_size());
  show_page(Page::GROUPS);
  request(_("Loading..."), "state", {}, [this](ReaderMapping const& reply) {
    read_state(reply);
    read_groups(reply);
    if (m_groups.empty())
      m_status = _("Enter the address of a Nostr relay with groups, such as relay.example");
  });
}

CommunityScreen::~CommunityScreen()
{
}

void
CommunityScreen::place(gui::RectComponent& component, Rect const& position)
{
  m_layout.emplace_back(&component, position);
}

void
CommunityScreen::resize(Size const& size_)
{
  GUIScreen::resize(size_);
  int const x = size.width() / 2 - 340;
  int const y = size.height() / 2 - 250;
  for (auto const& [component, position] : m_layout)
    component->set_rect(Rect(position.left() + x, position.top() + y, position.right() + x, position.bottom() + y));
}

void
CommunityScreen::update(float delta)
{
  GUIScreen::update(delta);
  m_client.update();
}

void
CommunityScreen::request(std::string const& activity, std::string const& name,
                         CommunityClient::Fields const& fields, CommunityClient::ReplyHandler on_reply)
{
  // The helper reads one field per line.
  for (auto const& field : fields)
  {
    if (field.second.find('\n') != std::string::npos)
    {
      m_status = _("This name cannot be used");
      return;
    }
  }

  m_status = activity;
  m_client.request(name, fields,
                   [this, on_reply = std::move(on_reply)](ReaderMapping const& reply) {
                     m_ready = true;
                     m_committed = false;
                     m_status.clear();
                     on_reply(reply);
                     refresh();
                   },
                   [this](std::string const& error) {
                     m_ready = true;
                     m_committed = false;
                     m_status = _(error);
                     refresh();
                   });
  refresh();
}

void
CommunityScreen::show_page(Page page)
{
  m_client.cancel();
  m_status.clear();
  m_page = page;
  m_input->set_text("");
  refresh();
}

CommunityScreen::Identity const*
CommunityScreen::identity() const
{
  auto const it = std::find_if(m_identities.begin(), m_identities.end(),
                               [this](auto const& entry) { return entry.id == m_active_identity; });
  return it == m_identities.end() ? nullptr : &*it;
}

std::string
CommunityScreen::group_label() const
{
  return m_group.id.empty() ? _("none") : std::format("{} ({})", m_group.name, m_group.relay);
}

/** Give all controls the content for the current page and data. */
void
CommunityScreen::refresh()
{
  bool const idle = !m_client.busy();
  bool const switchable = m_ready && !m_committed;
  using Rows = std::vector<CommunityList::Row>;
  Rows rows;

  auto const set = [](ChalkButton& button, std::string text, ChalkButton::Callback callback, bool selected = false) {
    button.show();
    button.set(std::move(text), std::move(callback), selected);
  };
  // Leaving a page cancels its request. Everything else waits for the reply.
  auto const when = [](bool condition, ChalkButton::Callback callback) {
    return condition ? std::move(callback) : ChalkButton::Callback();
  };

  for (auto* button : m_actions)
    button->hide();

  set(*m_tabs[0], _("Browse"), when(switchable, [this] { show_page(Page::GROUPS); }),
      m_page == Page::GROUPS || m_page == Page::LEVELS ||
      (m_page == Page::DETAILS && m_details_origin == Page::LEVELS));
  set(*m_tabs[1], _("Installed"), when(switchable, [this] {
    show_page(Page::INSTALLED);
    m_levels.clear();
    request(_("Loading..."), "installed", {}, [this](ReaderMapping const& reply) { read_levels(reply); });
  }), m_page == Page::INSTALLED || (m_page == Page::DETAILS && m_details_origin == Page::INSTALLED));
  set(*m_tabs[2], _("Publish"), when(switchable, [this] {
    show_page(Page::DRAFTS);
    request(_("Loading..."), "drafts", {}, [this](ReaderMapping const& reply) {
      m_drafts.clear();
      for_each(reply, "drafts", [this](ReaderMapping const& draft) { m_drafts.push_back(text_of(draft, "path")); });
      if (m_drafts.empty())
        m_status = _("Save a level in the editor first. It will be listed here.");
    });
  }), m_page == Page::DRAFTS || m_page == Page::CONFIRM);
  set(*m_tabs[3], _("Identities"), when(switchable, [this] { show_page(Page::IDENTITIES); }),
      m_page == Page::IDENTITIES);
  set(*m_back_button, _("Back"), when(!m_committed, [this] { on_escape_press(); }));

  bool const has_input = m_page == Page::GROUPS || m_page == Page::IDENTITIES;
  bool const has_list = m_page != Page::DETAILS && m_page != Page::CONFIRM;
  if (has_input) { m_input->show(); m_input_button->show(); }
  else           { m_input->hide(); m_input_button->hide(); }
  if (has_list) m_list->show();
  else          m_list->hide();

  switch (m_page)
  {
    case Page::GROUPS:
      set(*m_input_button, _("Find groups"), when(idle, [this] { find_groups(); }));
      for (auto const& group : m_groups)
        rows.push_back({group.name, group.relay, [this, group] {
          m_group = group;
          browse();
        }});
      break;

    case Page::LEVELS:
      set(*m_actions[0], _("Refresh"), when(idle, [this] { browse(); }));
      set(*m_actions[1], _("Join group"), when(idle, [this] { join(); }));
      [[fallthrough]];
    case Page::INSTALLED:
      for (auto const& level : m_levels)
        rows.push_back({level.title,
                        std::format("{}  {}", difficulty_label(level.difficulty),
                                    level.installed && m_page == Page::LEVELS ? _("installed") : shorten(level.publisher)),
                        [this, level] { open_level(level); }});
      break;

    case Page::DETAILS:
      if (m_level.installed)
        set(*m_actions[0], _("Play"), when(idle, [this] { play_level(); }));
      else
        set(*m_actions[0], _("Install"), when(idle, [this] { install_level(); }));
      break;

    case Page::DRAFTS:
      for (auto const& path : m_drafts)
        rows.push_back({System::cut_file_extension(path), "", [this, path] { check_draft(path); }});
      break;

    case Page::CONFIRM:
      set(*m_actions[0], std::format("{} {}", _("Difficulty:"), difficulties[m_difficulty].label.translate()),
          when(idle, [this] {
            m_difficulty = (m_difficulty + 1) % difficulties.size();
            refresh();
          }));
      set(*m_actions[1], _("Publish"), when(idle && identity() && !m_group.id.empty(), [this] { publish(); }));
      break;

    case Page::IDENTITIES:
      set(*m_input_button, _("Create"), when(idle, [this] { add_identity(false); }));
      set(*m_actions[0], _("Import from clipboard"), when(idle, [this] { add_identity(true); }));
      set(*m_actions[1], _("Copy public key"), when(idle && identity(), [this] {
        SDL_SetClipboardText(identity()->npub.c_str());
        m_status = _("The public key is on the clipboard.");
      }));
      set(*m_actions[2], _("Copy secret key"), when(idle && identity(), [this] { copy_secret(); }));
      for (auto const& entry : m_identities)
        rows.push_back({entry.name, shorten(entry.npub), [this, id = entry.id] {
          request(_("Loading..."), "activate", {{"id", id}},
                  [this](ReaderMapping const& reply) { read_state(reply); });
        }, entry.id == m_active_identity});
      break;
  }

  if (m_committed)
    rows.clear();
  m_list->set_rows(std::move(rows));
}

void
CommunityScreen::read_state(ReaderMapping const& reply)
{
  m_identities.clear();
  m_active_identity.clear();
  for_each(reply, "identities", [this](ReaderMapping const& entry) {
    m_identities.push_back({text_of(entry, "id"), text_of(entry, "name"), text_of(entry, "npub")});
    if (entry.get<bool>("active"))
      m_active_identity = m_identities.back().id;
  });
}

void
CommunityScreen::read_groups(ReaderMapping const& reply)
{
  m_groups.clear();
  for_each(reply, "groups", [this](ReaderMapping const& entry) {
    m_groups.push_back({text_of(entry, "relay"), text_of(entry, "id"), text_of(entry, "name")});
  });
}

void
CommunityScreen::read_levels(ReaderMapping const& reply)
{
  m_levels.clear();
  for_each(reply, "levels", [this](ReaderMapping const& entry) {
    m_levels.push_back({text_of(entry, "id"), text_of(entry, "title"), text_of(entry, "author"),
                        text_of(entry, "license"), text_of(entry, "difficulty"), text_of(entry, "publisher"),
                        entry.get<bool>("installed")});
  });
  if (m_levels.empty())
    m_status = m_page == Page::LEVELS ? _("This group has no Pingus levels yet.") : _("No levels installed yet.");
}

void
CommunityScreen::find_groups()
{
  if (m_input->get_text().empty())
  {
    m_status = _("Enter the address of a Nostr relay with groups, such as relay.example");
    return;
  }
  request(_("Looking for groups..."), "groups", {{"relay", m_input->get_text()}},
          [this](ReaderMapping const& reply) {
            read_groups(reply);
            if (m_groups.empty())
              m_status = _("This relay lists no public groups.");
          });
}

void
CommunityScreen::browse()
{
  show_page(Page::LEVELS);
  m_levels.clear();
  request(_("Loading levels..."), "browse",
          {{"relay", m_group.relay}, {"group", m_group.id}, {"name", m_group.name}},
          [this](ReaderMapping const& reply) {
            read_levels(reply);
            // Offer the group again when coming back to an empty page.
            auto const known = std::any_of(m_groups.begin(), m_groups.end(), [this](auto const& group) {
              return group.relay == m_group.relay && group.id == m_group.id;
            });
            if (!known)
              m_groups.push_back(m_group);
            if (auto const skipped = text_of(reply, "skipped"); skipped != "0")
              m_status = std::format("{} {}", _("Unsupported levels left out:"), skipped);
          });
}

void
CommunityScreen::join()
{
  if (!identity())
  {
    m_status = _("Create an identity first.");
    return;
  }
  request(_("Joining the group..."), "join",
          {{"relay", m_group.relay}, {"group", m_group.id}, {"identity", m_active_identity}},
          [this](ReaderMapping const&) {
            m_status = std::format("{} {}", _("The relay accepted the request to join as"), identity()->name);
          });
}

void
CommunityScreen::open_level(Level const& level)
{
  // The reference points into a row that is about to be replaced.
  Level const selected = level;
  Page const origin = m_page;
  show_page(Page::DETAILS);
  m_details_origin = origin;
  m_level = selected;
  m_preview = Sprite();
  request(_("Loading..."), "preview", {{"id", m_level.id}}, [this](ReaderMapping const& reply) {
    m_preview = Sprite(Surface(Pathname(text_of(reply, "image"), Pathname::SYSTEM_PATH)));
  });
}

void
CommunityScreen::install_level()
{
  request(_("Installing..."), "install", {{"id", m_level.id}}, [this](ReaderMapping const&) {
    m_level.installed = true;
    for (auto& level : m_levels)
      if (level.id == m_level.id)
        level.installed = true;
    m_status = _("Installed. You can play this level offline.");
  });
}

void
CommunityScreen::play_level()
{
  // The helper compares the file with the signed original first.
  request(_("Loading..."), "play", {{"id", m_level.id}}, [](ReaderMapping const& reply) {
    Pathname const path(text_of(reply, "path"), Pathname::SYSTEM_PATH);
    ScreenManager::instance()->push_screen(
      std::make_shared<StartScreen>(PLFResMgr::load_plf_from_filename(path)));
  });
}

void
CommunityScreen::check_draft(std::string const& path_)
{
  std::string const path = path_;
  request(_("Checking the level..."), "check", {{"path", path}}, [this, path](ReaderMapping const& reply) {
    m_draft = {path, text_of(reply, "title"), text_of(reply, "author"),
               text_of(reply, "license"), text_of(reply, "sha256")};
    m_page = Page::CONFIRM;
    if (!identity())
      m_status = _("Create an identity first.");
    else if (m_group.id.empty())
      m_status = _("Open the group you want to publish in under Browse first.");
  });
}

void
CommunityScreen::publish()
{
  m_committed = true;
  request(_("Publishing..."), "publish",
          {{"relay", m_group.relay}, {"group", m_group.id}, {"identity", m_active_identity},
           {"path", m_draft.path}, {"sha256", m_draft.sha256}, {"difficulty", difficulties[m_difficulty].id}},
          [this](ReaderMapping const&) {
            m_page = Page::DRAFTS;
            m_status = std::format("{} {}", _("Published:"), m_draft.title);
          });
}

void
CommunityScreen::add_identity(bool import)
{
  if (m_input->get_text().empty())
  {
    m_status = _("Enter a name for the identity. Only you will see it.");
    return;
  }

  CommunityClient::Fields fields{{"name", m_input->get_text()}};
  if (import)
  {
    // Never show the key, and accept the line break of a copied line.
    char* const clipboard = SDL_GetClipboardText();
    std::string secret = clipboard ? clipboard : "";
    SDL_free(clipboard);
    std::erase_if(secret, [](unsigned char c) { return c <= 0x20; });
    if (secret.size() > 128)
      secret.clear();
    fields.emplace_back("secret", secret);
  }
  request(_("Loading..."), import ? "import" : "create", fields, [this](ReaderMapping const& reply) {
    read_state(reply);
    m_input->set_text("");
    m_status = _("Keep a copy of the secret key. It cannot be replaced when it is lost.");
  });
}

void
CommunityScreen::copy_secret()
{
  request(_("Loading..."), "export", {{"id", m_active_identity}}, [this](ReaderMapping const& reply) {
    SDL_SetClipboardText(text_of(reply, "secret").c_str());
    m_status = _("The secret key is on the clipboard. Anybody who has it can publish as you.");
  });
}

void
CommunityScreen::on_escape_press()
{
  if (m_committed)
    return;

  switch (m_page)
  {
    case Page::LEVELS:
      show_page(Page::GROUPS);
      break;
    case Page::DETAILS:
      show_page(m_details_origin);
      break;
    case Page::CONFIRM:
      show_page(Page::DRAFTS);
      break;
    default:
      ScreenManager::instance()->pop_screen();
      break;
  }
}

void
CommunityScreen::on_action_up_press()
{
  m_list->scroll_by(-1);
}

void
CommunityScreen::on_action_down_press()
{
  m_list->scroll_by(1);
}

void
CommunityScreen::on_mouse_wheel(float, float y)
{
  m_list->wheel(y);
}

void
CommunityScreen::draw_background(DrawingContext& gc)
{
  for (int y = 0; y < gc.get_height(); y += m_wood.get_height())
    for (int x = 0; x < gc.get_width(); x += m_wood.get_width())
      gc.draw(m_wood, Vector2i(x, y));
  gc.draw(m_blackboard, Vector2i(gc.get_width() / 2, gc.get_height() / 2));
}

void
CommunityScreen::draw_foreground(DrawingContext& gc)
{
  gc.push_modelview();
  gc.translate(size.width() / 2 - 340, size.height() / 2 - 250);

  gc.print_center(fonts::chalk_large, Vector2i(340, 10), _("Community Levels"));

  int const line = fonts::chalk_normal.get_height();
  auto const print = [&](int x, int y, int width, std::string const& text) {
    gc.print_fitted(fonts::chalk_normal, geom::origin::TOP_LEFT, {x, y}, {width, line}, text);
  };
  // Titles and credits come from strangers. Show them without translation.
  auto const row = [&](int x, int y, int width, std::string const& label, std::string const& value) {
    gc.print_left(fonts::chalk_small, Vector2i(x, y), label);
    print(x, y + 18, width, value);
  };

  switch (m_page)
  {
    case Page::GROUPS:
      if (m_input->get_text().empty() && !m_input->has_focus())
        gc.print_left(fonts::editor, Vector2i(field_area.left() + 8, field_area.top() + 6), _("Nostr relay address"));
      break;

    case Page::LEVELS:
      print(50, 108, 580, group_label());
      break;

    case Page::DETAILS:
      if (m_preview)
        gc.draw(m_preview, Vector2i(50, 130));
      row(390, 126, 240, _("Title"), m_level.title);
      row(390, 176, 240, _("Author"), m_level.author);
      row(390, 226, 240, _("Difficulty"), difficulty_label(m_level.difficulty));
      row(390, 276, 240, _("License"), m_level.license);
      row(50, 350, 580, _("Published by"), m_level.publisher);
      break;

    case Page::DRAFTS:
      print(50, 108, 580, _("Choose a level saved in the editor"));
      break;

    case Page::CONFIRM:
      row(50, 104, 580, _("Title"), m_draft.title);
      row(50, 152, 580, _("Author credit, as saved in the level"), m_draft.author);
      row(50, 200, 580, _("License"), m_draft.license);
      row(50, 248, 580, _("Group"), group_label());
      row(50, 296, 580, _("Identity"), identity() ? identity()->name : _("none"));
      gc.print_left(fonts::chalk_small, Vector2i(50, 350),
                    StringFormat::break_line(_("Publishing is public. Others can copy the level and its "
                                               "author credit, and you cannot reliably take it back."),
                                             580, fonts::chalk_small));
      break;

    case Page::IDENTITIES:
      if (m_input->get_text().empty() && !m_input->has_focus())
        gc.print_left(fonts::editor, Vector2i(field_area.left() + 8, field_area.top() + 6), _("Name of a new identity"));
      break;

    case Page::INSTALLED:
      break;
  }

  gc.print_left(fonts::chalk_small, Vector2i(170, 450),
                StringFormat::break_line(m_status, 460, fonts::chalk_small));
  gc.pop_modelview();
}

} // namespace pingus
