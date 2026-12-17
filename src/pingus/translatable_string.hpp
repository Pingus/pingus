// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_PINGUS_TRANSLATABLE_STRING_HPP
#define HEADER_PINGUS_PINGUS_TRANSLATABLE_STRING_HPP

#include <string>
#include <utility>

namespace pingus {

/** Keep the source message until the widget measures or draws it.
    A shortcut or other literal suffix stays outside the catalog lookup. */
class TranslatableString
{
public:
  TranslatableString() = default;
  explicit TranslatableString(std::string msgid, std::string suffix = {}) :
    m_msgid(std::move(msgid)),
    m_suffix(std::move(suffix))
  {}

  static TranslatableString literal(std::string text)
  {
    return TranslatableString({}, std::move(text));
  }

  std::string const& msgid() const { return m_msgid; }
  std::string translate() const;

private:
  std::string m_msgid;
  std::string m_suffix;
};

/** Mark source literals for xgettext, deferring translation until use. */
inline TranslatableString N_(std::string msgid, std::string suffix = {})
{
  return TranslatableString(std::move(msgid), std::move(suffix));
}

} // namespace pingus

#endif
