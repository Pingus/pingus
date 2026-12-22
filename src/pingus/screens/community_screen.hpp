// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_SCREENS_COMMUNITY_SCREEN_HPP
#define HEADER_PINGUS_PINGUS_SCREENS_COMMUNITY_SCREEN_HPP

#include <array>
#include <string>
#include <utility>
#include <vector>

#include "engine/display/sprite.hpp"
#include "engine/gui/rect_component.hpp"
#include "engine/screen/gui_screen.hpp"
#include "pingus/community_client.hpp"

namespace pingus {

class ChalkButton;
class CommunityList;

namespace editor {
class Inputbox;
} // namespace editor

/** Identities, browsing and publishing for the Nostr level groups. */
class CommunityScreen : public GUIScreen
{
private:
  enum class Page { GROUPS, LEVELS, DETAILS, INSTALLED, DRAFTS, CONFIRM, IDENTITIES };

  struct Identity
  {
    std::string id;
    std::string name;
    std::string npub;
  };

  struct Group
  {
    std::string relay;
    std::string id;
    std::string name;
  };

  struct Level
  {
    std::string id;
    std::string title;
    std::string author;
    std::string license;
    std::string difficulty;
    std::string publisher;
    bool installed = false;
  };

  struct Draft
  {
    std::string path;
    std::string title;
    std::string author;
    std::string license;
    std::string sha256;
  };

public:
  CommunityScreen();
  ~CommunityScreen() override;

  void draw_background(DrawingContext& gc) override;
  void draw_foreground(DrawingContext& gc) override;
  void update(float delta) override;
  void resize(Size const& size) override;

  void on_escape_press() override;
  void on_action_up_press() override;
  void on_action_down_press() override;
  void on_mouse_wheel(float x, float y) override;

private:
  void show_page(Page page);
  void refresh();
  void place(gui::RectComponent& component, Rect const& position);

  /** Start a request, and show \a activity until it has been answered. */
  void request(std::string const& activity, std::string const& name,
               CommunityClient::Fields const& fields, CommunityClient::ReplyHandler on_reply);

  void read_state(ReaderMapping const& reply);
  void read_groups(ReaderMapping const& reply);
  void read_levels(ReaderMapping const& reply);

  void find_groups();
  void browse();
  void join();
  void open_level(Level const& level);
  void install_level();
  void play_level();
  void check_draft(std::string const& path);
  void publish();
  void add_identity(bool import);
  void copy_secret();

  std::string group_label() const;
  Identity const* identity() const;

private:
  CommunityClient m_client;
  Sprite m_wood;
  Sprite m_blackboard;

  Page m_page = Page::GROUPS;
  Page m_details_origin = Page::LEVELS;
  std::string m_status;
  /** Known identities and groups have been read. */
  bool m_ready = false;
  /** A publication that has been sent cannot be taken back by leaving. */
  bool m_committed = false;

  std::vector<Identity> m_identities;
  std::string m_active_identity;
  std::vector<Group> m_groups;
  Group m_group;
  std::vector<Level> m_levels;
  Level m_level;
  Sprite m_preview;
  std::vector<std::string> m_drafts;
  Draft m_draft;
  size_t m_difficulty = 1;

  std::vector<std::pair<gui::RectComponent*, Rect>> m_layout;
  CommunityList* m_list;
  editor::Inputbox* m_input;
  ChalkButton* m_input_button;
  ChalkButton* m_back_button;
  std::array<ChalkButton*, 4> m_tabs;
  std::array<ChalkButton*, 3> m_actions;

private:
  CommunityScreen(CommunityScreen const&) = delete;
  CommunityScreen& operator=(CommunityScreen const&) = delete;
};

} // namespace pingus

#endif
