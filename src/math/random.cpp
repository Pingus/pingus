// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "math/random.hpp"

#include <locale>
#include <sstream>

#include "util/snapshot.hpp"

namespace pingus {

void Random::snapshot(Snapshot& archive)
{
  // Use the standard engine state representation, independent of the
  // library's object layout and the user's number formatting.
  std::string state;
  if (!archive.reading())
  {
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream << m_engine;
    state = stream.str();
  }
  archive.string(state, 8192);
  if (archive.reading())
  {
    std::istringstream stream(state);
    stream.imbue(std::locale::classic());
    if (!(stream >> m_engine))
      throw std::runtime_error("Invalid random generator state");
  }
}

} // namespace pingus
