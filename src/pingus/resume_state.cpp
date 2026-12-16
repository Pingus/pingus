// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include "pingus/resume_state.hpp"

#include <filesystem>

#include <logmich/log.hpp>

#include "pingus/state_hash.hpp"
#include "util/pathname.hpp"
#include "util/snapshot.hpp"
#include "util/system.hpp"

namespace pingus {
namespace {

constexpr size_t max_file_size = 128 * 1024 * 1024;

struct Header
{
  std::string name;
  Pathname::Type type = Pathname::INVALID;
  std::string path;
  Camera2D::View view;
  ActionName::Enum selection = ActionName::WALKER;

  void snapshot(Snapshot& ar)
  {
    ar.expect(uint32_t{0x4d535250}); // PRSM
    ar.expect(uint32_t{1});
    ar.string(name, 4096);
    ar.enumeration(type, Pathname::SYSTEM_PATH, Pathname::DATA_PATH);
    ar.string(path, 32768);
    ar(view.x, view.y, view.scale, view.fitted);
    ar.enumeration(selection, ActionName::ANGEL, ActionName::WALKER);
  }
};

void check_header(Snapshot& archive, std::string_view header)
{
  StateHash hash;
  for (char c : header) hash.add_u8(static_cast<uint8_t>(c));
  archive.expect(static_cast<uint32_t>(hash.get()));
  archive.expect(static_cast<uint32_t>(hash.get() >> 32));
}

} // namespace

std::string
ResumeState::filename()
{
  return System::get_statedir() + "resume.dat";
}

void
ResumeState::save(std::string const& file, Server& server, Camera2D::View view, ActionName::Enum selection)
{
  auto const level = server.get_plf();
  auto const& source = level.get_source();
  Header header{level.get_resname(), source.get_type(), source.get_raw_path(), view, selection};
  if (header.type == Pathname::SYSTEM_PATH)
    header.path = std::filesystem::absolute(header.path).string();

  Snapshot fields;
  fields(header);
  auto metadata = std::move(fields).finish();
  Snapshot prefix;
  prefix.string(metadata, 65536);
  check_header(prefix, metadata);
  auto data = std::move(prefix).finish();
  data += server.save_snapshot();
  if (data.size() > max_file_size)
    throw std::runtime_error("Resume file too large");
  System::write_file(file, data);
}

ResumeState
ResumeState::load(std::string const& file)
{
  if (!std::filesystem::exists(file)) return {};
  if (std::filesystem::file_size(file) > max_file_size)
    throw std::runtime_error("Resume file too large");
  auto const data = System::read_file(file);
  Snapshot prefix(data);
  std::string metadata;
  prefix.string(metadata, 65536);
  check_header(prefix, metadata);
  Header header;
  Snapshot fields(metadata);
  fields(header);
  std::move(fields).finish();

  PingusLevel level(header.name, Pathname(header.path, header.type));
  auto server = Server::load_snapshot(level, prefix.remaining());
  return {std::move(server), header.view, header.selection};
}

void
ResumeState::discard()
{
  std::error_code ec;
  std::filesystem::remove(filename(), ec);
  if (ec) log_warn("Cannot remove resume file: {}", ec.message());
}

} // namespace pingus
