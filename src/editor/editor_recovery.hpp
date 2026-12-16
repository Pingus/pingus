// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_EDITOR_EDITOR_RECOVERY_HPP
#define HEADER_PINGUS_EDITOR_EDITOR_RECOVERY_HPP

#include <string>

namespace pingus::editor {

class EditorLevel;

/** One independent recovery copy per edited document. Only the editor
    that created a copy retires it, and only on a successful save or undo. */
class EditorRecovery
{
public:
  EditorRecovery(std::string directory, EditorLevel const& level);

  void update(float seconds, EditorLevel const& level);
  void checkpoint(EditorLevel const& level);
  void saved(EditorLevel const& level, std::string const& destination);
  bool is_copy(std::string const& filename) const;

  std::string const& directory() const { return m_directory; }

private:
  std::string m_directory;
  std::string m_baseline;
  std::string m_last_copy;
  std::string m_path;
  float m_elapsed = 0;

  void retire(std::string const& destination);
};

} // namespace pingus::editor

#endif
