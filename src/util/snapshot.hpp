// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef HEADER_PINGUS_UTIL_SNAPSHOT_HPP
#define HEADER_PINGUS_UTIL_SNAPSHOT_HPP

#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace pingus {

/** Field-wise, little-endian serialization. A reader borrows the input.
    Read into a fresh simulation and publish it only after finish(). */
class Snapshot
{
public:
  Snapshot() = default;
  explicit Snapshot(std::string_view input) : m_reading(true), m_input(input) {}

  bool reading() const { return m_reading; }
  std::string_view remaining() const { return m_input; }

  template<typename... T>
  void operator()(T&... fields)
  {
    (field(fields), ...);
  }

  template<typename T>
  void expect(T expected)
  {
    T value = expected;
    field(value);
    if (value != expected)
      throw std::runtime_error("Snapshot does not match the current level or format");
  }

  template<typename T>
  void enumeration(T& value, T first, T last)
  {
    int index = static_cast<int>(value);
    field(index);
    if (index < static_cast<int>(first) || index > static_cast<int>(last))
      throw std::runtime_error("Invalid snapshot enumeration");
    value = static_cast<T>(index);
  }

  void bytes(void* buffer, size_t count);
  void string(std::string& value, size_t limit);
  std::string finish() &&;

private:
  void field(uint32_t& value);
  void field(int& value);
  void field(float& value);
  void field(bool& value);

  template<typename T>
  void field(T& value) { value.snapshot(*this); }

  bool m_reading = false;
  std::string_view m_input;
  std::string m_output;
};

} // namespace pingus

#endif
