// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "editor/editor_recovery.hpp"

#include <ctime>
#include <filesystem>
#include <random>
#include <utility>

#include <logmich/log.hpp>

#include "editor/editor_level.hpp"
#include "util/system.hpp"

namespace pingus::editor {

namespace fs = std::filesystem;

EditorRecovery::EditorRecovery(std::string directory, EditorLevel const& level) :
  m_directory(std::move(directory)),
  m_baseline(level.serialize())
{
}

bool
EditorRecovery::is_copy(std::string const& filename) const
{
  std::error_code ec;
  return fs::equivalent(fs::absolute(filename).parent_path(), m_directory, ec);
}

void
EditorRecovery::update(float seconds, EditorLevel const& level)
{
  m_elapsed += seconds;
  if (m_elapsed >= 15.0f)
  {
    m_elapsed = 0;
    checkpoint(level);
  }
}

void
EditorRecovery::checkpoint(EditorLevel const& level)
{
  // Compare the actual document, including edits made directly on objects.
  // Never run the in-place sort used by an explicit save during a drag.
  auto contents = level.serialize();
  if (contents == m_baseline)
  {
    retire({});
    return;
  }
  if (contents == m_last_copy && System::exist(m_path))
    return;

  if (m_path.empty())
  {
    auto const now = std::time(nullptr);
    char stamp[32]{};
    if (auto const* local = std::localtime(&now))
      std::strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H-%M-%S", local);
    std::random_device random;
    auto const prefix = std::string(stamp) + "-" + std::to_string(random());
    auto const base = fs::path(m_directory) / prefix;
    m_path = base.generic_string() + ".pingus";
    for (unsigned int i = 1; System::exist(m_path); ++i)
      m_path = base.generic_string() + "-" + std::to_string(i) + ".pingus";
  }
  System::write_file(m_path, contents);
  m_last_copy = std::move(contents);
}

void
EditorRecovery::retire(std::string const& destination)
{
  if (m_path.empty())
    return;

  std::error_code ec;
  if (destination.empty() || !fs::equivalent(m_path, destination, ec))
  {
    fs::remove(m_path, ec);
    if (ec)
      log_warn("Cannot remove recovery copy {}: {}", m_path, ec.message());
  }
  m_path.clear();
  m_last_copy.clear();
}

void
EditorRecovery::saved(EditorLevel const& level, std::string const& destination)
{
  m_baseline = level.serialize();
  retire(destination);
}

} // namespace pingus::editor
