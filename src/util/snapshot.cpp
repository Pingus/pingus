// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "util/snapshot.hpp"

#include <bit>
#include <cmath>
#include <cstring>

namespace pingus {

void Snapshot::bytes(void* buffer, size_t count)
{
  if (reading())
  {
    if (count > m_input.size())
      throw std::runtime_error("Truncated snapshot");
    std::memcpy(buffer, m_input.data(), count);
    m_input.remove_prefix(count);
  }
  else
  {
    m_output.append(static_cast<char const*>(buffer), count);
  }
}

void Snapshot::field(uint32_t& value)
{
  uint8_t data[4];
  if (reading())
  {
    bytes(data, sizeof(data));
    value = 0;
    for (unsigned i = 0; i < 4; ++i)
      value |= static_cast<uint32_t>(data[i]) << (8 * i);
  }
  else
  {
    for (unsigned i = 0; i < 4; ++i)
      data[i] = static_cast<uint8_t>(value >> (8 * i));
    bytes(data, sizeof(data));
  }
}

void Snapshot::field(int& value)
{
  uint32_t bits = std::bit_cast<uint32_t>(value);
  field(bits);
  value = std::bit_cast<int>(bits);
}

void Snapshot::field(float& value)
{
  uint32_t bits = std::bit_cast<uint32_t>(value);
  field(bits);
  value = std::bit_cast<float>(bits);
  if (!std::isfinite(value))
    throw std::runtime_error("Non-finite snapshot value");
}

void Snapshot::field(bool& value)
{
  uint8_t byte = value ? 1 : 0;
  bytes(&byte, 1);
  if (byte > 1)
    throw std::runtime_error("Invalid snapshot flag");
  value = byte != 0;
}

void Snapshot::string(std::string& value, size_t limit)
{
  if (value.size() > limit || value.size() > UINT32_MAX)
    throw std::runtime_error("Snapshot field too large");
  auto count = static_cast<uint32_t>(value.size());
  field(count);
  if (reading())
  {
    if (count > limit || count > m_input.size())
      throw std::runtime_error("Invalid snapshot field length");
    value.resize(count);
  }
  bytes(value.data(), count);
}

std::string Snapshot::finish() &&
{
  if (!m_input.empty())
    throw std::runtime_error("Unexpected data after snapshot");
  return std::move(m_output);
}

} // namespace pingus
