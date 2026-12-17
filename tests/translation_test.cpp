// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include "editor/label.hpp"
#include "pingus/action_name.hpp"
#include "pingus/config_manager.hpp"
#include "pingus/gettext.h"

namespace pingus {
namespace {

class TranslationTest : public ::testing::Test
{
protected:
  ConfigManager config;
  tinygettext::Language previous = dictionary_manager.get_language();

  void SetUp() override
  {
    dictionary_manager.add_directory("data/po");
    config.set_language(tinygettext::Language::from_name("en"));
  }

  void TearDown() override
  {
    dictionary_manager.remove_directory("data/po");
    dictionary_manager.set_language(previous);
  }
};

TEST_F(TranslationTest, existing_widgets_follow_language_changes)
{
  editor::Label label(N_("Story"));
  auto const action = ActionName::to_screenname(ActionName::BASHER);
  EXPECT_EQ(label.get_text(), "Story");
  EXPECT_EQ(action.translate(), "Basher");

  config.set_language(tinygettext::Language::from_name("de"));
  EXPECT_NE(_("Story"), "Story");
  EXPECT_EQ(label.get_text(), _("Story"));
  EXPECT_EQ(action.translate(), _("Basher"));

  config.set_language(tinygettext::Language::from_name("en"));
  EXPECT_EQ(label.get_text(), "Story");
  EXPECT_EQ(action.translate(), "Basher");
}

TEST_F(TranslationTest, only_the_message_is_translated)
{
  auto const shortcut = N_("Exit", " (Esc)");
  editor::Label filename(TranslatableString::literal("Exit"));
  config.set_language(tinygettext::Language::from_name("de"));
  EXPECT_NE(_("Exit"), "Exit");
  EXPECT_EQ(shortcut.translate(), _("Exit") + " (Esc)");
  EXPECT_EQ(filename.get_text(), "Exit");
  EXPECT_TRUE(TranslatableString().translate().empty());
}

} // namespace
} // namespace pingus
