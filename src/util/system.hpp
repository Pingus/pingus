// Pingus - A free Lemmings clone
// Copyright (C) 1999 Ingo Ruhnke <grumbel@gmail.com>
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <http://www.gnu.org/licenses/>.

#ifndef HEADER_PINGUS_UTIL_SYSTEM_HPP
#define HEADER_PINGUS_UTIL_SYSTEM_HPP

#include <stdint.h>
#include <string>
#include <vector>

namespace pingus {

class Pathname;

/** Profile roots, each including the trailing slash. */
struct UserDirectories
{
  std::string config;
  std::string data;
  std::string state;
  std::string cache;

  static UserDirectories create(std::string const& userdir = {});
};

/** A wrapper class around some system dependend functions (mostly
    POSIX stuff) */
class System
{
private:
  static std::string default_email;
  static std::string default_username;

  static UserDirectories directories;

public:
  enum FileType { DE_DIRECTORY, DE_FILE };

  struct DirectoryEntry
  {
    FileType type;
    std::string name;

    DirectoryEntry(std::string const&, FileType t = DE_FILE);
  };

  ///
  typedef std::vector<DirectoryEntry> Directory;
  typedef Directory::iterator DirectoryIter;

  /** List directory entries except "." and "..". */
  static Directory opendir(std::string const& pathname);
  static std::vector<std::string> opendir_recursive(std::string const& pathname);

  static std::string get_file_extension(std::string const& filename);
  static std::string cut_file_extension(std::string const& filename);

  /** Check if a file is avaiblable (no checking for permissens is currently performed)
      @param filename The name of the file
      @return True, if the file exist, false otherwise */
  static bool exist(std::string const& filename);

  /** Creates directory if it does not already exist.
      @param dir The name of the directory */
  static void create_dir(std::string const& dir);

  /** Check if all needed directories are available, if not then create
      them. */
  static void init_directories(std::string const& userdir = {});

  /** Strips directory from filenames
      @param filename The complete filename */
  static std::string basename(std::string const& filename);

  /** Strips basename from pathnames (see dirname(3))
      @param filename The complete filename */
  static std::string dirname(std::string const& filename);

  static std::string const& get_configdir() { return directories.config; }
  static std::string const& get_userdir() { return directories.data; }
  static std::string const& get_statedir() { return directories.state; }
  static std::string const& get_cachedir() { return directories.cache; }

  /** Returns the Username how the current user or an empty string */
  static std::string get_username();

  /** Returns the EMail of the user or an empty string */
  static std::string get_email();

  /** Get the currently country code, in a two letter ISO 639 syntax */
  static std::string get_language();

  /** Return the modification time of a file */
  static uint64_t get_mtime(std::string const& filename);

  /** Removes all '..', double slashes and such from a pathname and
      makes it absolute */
  static std::string realpath(std::string const& pathname);

  /** Removes all '..', double slashes and such from a pathname */
  static std::string normalize_path(std::string const& pathname);

  /** Read a file and generate a checksum and return it. The checksum
      generation is very primitiv and should probably be replaced by CRC
      or md5. */
  static std::string checksum (std::string const& filename);
  static std::string checksum (Pathname const& pathname);

  /** Write \a content to the given filename atomically */
  static void write_file(std::string const& filename, std::string const& content);

  /** Read entire file into a string. On Android uses SDL_RWFromFile so APK
      assets are visible; elsewhere uses the normal filesystem. */
  static std::string read_file(std::string const& filename);

private:
  System (System const&);
  System& operator= (System const&);
};

} // namespace pingus

#endif

/* EOF */
