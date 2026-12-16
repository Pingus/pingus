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

#include "util/system.hpp"

#ifdef ANDROID
#include <SDL3/SDL.h>
#endif

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <fcntl.h>
#include <system_error>
#include <set>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#include <CoreFoundation/CFLocale.h>
#include <CoreFoundation/CFString.h>
#endif

#ifndef _WIN32
#  include <dirent.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <unistd.h>
#  if !defined(__APPLE__) && !defined(__EMSCRIPTEN__) && !defined(ANDROID) && !defined(PINGUS_NO_XDGCPP)
#    include <xdg.h>
#    define PINGUS_XDG_PROFILE
#  endif
#else /* _WIN32 */
#  define NOGDI
#  include <windows.h>
#  include <direct.h>
#  include <sys/stat.h>
#  include <sys/types.h>
#  include <io.h>
#define chdir  _chdir
#define access _access
#define F_OK   0
#endif

#include <logmich/log.hpp>

#include "pingus/globals.hpp"
#include "util/pathname.hpp"
#include "util/raise_exception.hpp"

namespace pingus {

UserDirectories System::directories;
std::string System::default_email;
std::string System::default_username;


#ifdef ANDROID
namespace {

/** Paths of every file under the APK assets/ tree (no leading "./").
    Generated at package time as android-asset-index.txt. */
std::vector<std::string> const& android_asset_index()
{
  static std::vector<std::string> index = [] {
    std::vector<std::string> out;
    try
    {
      std::string data = System::read_file("android-asset-index.txt");
      std::string line;
      for (char c : data)
      {
        if (c == '\n' || c == '\r')
        {
          if (!line.empty() && line[0] != '#')
            out.push_back(line);
          line.clear();
        }
        else
        {
          line.push_back(c);
        }
      }
      if (!line.empty() && line[0] != '#')
        out.push_back(line);
    }
    catch (std::exception const& err)
    {
      log_warn("android-asset-index.txt: {}", err.what());
    }
    log_info("Android asset index: {} entries", out.size());
    return out;
  }();
  return index;
}

std::string android_normalize_dir_prefix(std::string pathname)
{
  // Empty datadir paths are relative asset paths ("levelsets", "images/…").
  while (!pathname.empty() && pathname.front() == '/')
    pathname.erase(pathname.begin());
  if (!pathname.empty() && pathname.back() == '/')
    pathname.pop_back();
  return pathname;
}

} // namespace
#endif


System::DirectoryEntry::DirectoryEntry(std::string const& n, FileType t)
  : type (t), name (n)
{
}

std::string
System::cut_file_extension(std::string const& filename)
{
  for(int i = static_cast<int>(filename.size()) - 1; i >= 0; --i)
  {
    if (filename[static_cast<size_t>(i)] == '.')
    {
      return filename.substr(0, static_cast<size_t>(i));
    }
    else if (filename[static_cast<size_t>(i)] == '/')
    {
      return filename;
    }
  }

  return filename;
}

std::string
System::get_file_extension(std::string const& filename)
{
  for(int i = static_cast<int>(filename.size()) - 1; i >= 0; --i)
  {
    if (filename[i] == '.')
    {
      return filename.substr(i+1);
    }
    else if (filename[i] == '/')
    {
      return std::string();
    }
  }

  return std::string();
}

System::Directory
System::opendir(std::string const& pathname)
{
  Directory dir_list;

#ifdef ANDROID
  {
    std::string prefix = android_normalize_dir_prefix(pathname);
    std::string prefix_slash = prefix.empty() ? std::string() : prefix + "/";
    std::set<std::string> seen_dirs;
    std::set<std::string> seen_files;

    for (std::string const& asset : android_asset_index())
    {
      if (!prefix.empty())
      {
        if (asset.size() <= prefix_slash.size() ||
            asset.compare(0, prefix_slash.size(), prefix_slash) != 0)
        {
          continue;
        }
      }

      std::string rest = prefix.empty() ? asset : asset.substr(prefix_slash.size());
      if (rest.empty())
        continue;

      auto slash = rest.find('/');
      if (slash == std::string::npos)
      {
        seen_files.insert(rest);
      }
      else
      {
        seen_dirs.insert(rest.substr(0, slash));
      }
    }

    for (std::string const& d : seen_dirs)
      dir_list.push_back(DirectoryEntry(d, DE_DIRECTORY));
    for (std::string const& f : seen_files)
      dir_list.push_back(DirectoryEntry(f, DE_FILE));
    return dir_list;
  }
#elif !defined(WIN32)
  DIR* dp;
  dirent* de;

  dp = ::opendir(pathname.c_str());

  if (dp == nullptr)
  {
    raise_exception(std::runtime_error, pathname << ": " << strerror(errno));
  }
  else
  {
    while ((de = ::readdir(dp)) != nullptr)
    {
      struct stat buf;
      stat((Pathname::join(pathname, de->d_name)).c_str(), &buf);

      if (strcmp(de->d_name, "..") != 0 &&
          strcmp(de->d_name, ".") != 0)
      {
        if (S_ISDIR(buf.st_mode))
        {
          dir_list.push_back(DirectoryEntry(de->d_name, DE_DIRECTORY));
        }
        else
        {
          dir_list.push_back(DirectoryEntry(de->d_name, DE_FILE));
        }
      }
    }

    closedir(dp);
  }
#else /* WIN32 */
  WIN32_FIND_DATA coFindData;
  std::string const search_path = Pathname::join(pathname, "*");
  HANDLE hFind = FindFirstFile(search_path.c_str(), &coFindData);

  if (hFind == INVALID_HANDLE_VALUE)
  {
    if (GetLastError() != ERROR_FILE_NOT_FOUND)
      log_error("System: Couldn't open: {}", pathname);
  }
  else
  {
    do
    {
      if (strcmp(coFindData.cFileName, "..") != 0 &&
          strcmp(coFindData.cFileName, ".") != 0)
      {
        if (coFindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
          dir_list.push_back(DirectoryEntry(coFindData.cFileName, System::DE_DIRECTORY));
        }
        else
        {
          dir_list.push_back(DirectoryEntry(coFindData.cFileName, System::DE_FILE));
        }
      }
    }
    while (FindNextFile(hFind,&coFindData));

    FindClose(hFind);
  }
#endif

  return dir_list;
}

std::vector<std::string>
System::opendir_recursive(std::string const& pathname)
{
  std::vector<std::string> lst;
  try
  {
    Directory dir = opendir(pathname);
    for(auto it = dir.begin(); it != dir.end(); ++it)
    {
      if (it->type == DE_DIRECTORY)
      {
        std::vector<std::string> subdir = opendir_recursive(Pathname::join(pathname, it->name));
        lst.insert(lst.end(), subdir.begin(), subdir.end());
      }
      else if (it->type == DE_FILE)
      {
        lst.push_back(Pathname::join(pathname, it->name));
      }
    }
  }
  catch(std::exception const& err)
  {
    log_warn("{}", err.what());
  }
  return lst;
}

// Returns the basic filename without the path
std::string
System::basename(std::string const& filename)
{
  // Should be replaced with STL
  char const* str = filename.c_str();
  int i;

  for(i = static_cast<int>(filename.size()) - 1; i >= 0; --i)
  {
    if (*(str + i) == '/') {
      break;
    }
  }

  return (str+i + 1);
}

std::string
System::dirname (std::string const& filename)
{
  char const* str = filename.c_str();
  int i;

  for(i = static_cast<int>(filename.size()) - 1; i >= 0; --i)
  {
    if (*(str + i) == '/') {
      break;
    }
  }

  return filename.substr(0, static_cast<size_t>(i));
}

bool
System::exist(std::string const& filename)
{
#ifdef ANDROID
  // access()/fopen cannot see APK assets; SDL routes relative paths to AssetManager.
  SDL_IOStream* io = SDL_IOFromFile(filename.c_str(), "rb");
  if (!io)
    return false;
  SDL_CloseIO(io);
  return true;
#else
  return !access(filename.c_str(), F_OK);
#endif
}

void
System::create_dir(std::string const& directory_)
{
  std::string directory = directory_;
#ifndef WIN32
  if (!exist(directory))
  {
    auto end = directory.end() - 1;
    if(*end == '/') {
      directory.erase(end);
    }
    log_info("System::create_dir: {}", directory);
    std::error_code ec;
    if (!std::filesystem::create_directories(directory, ec) && ec)
    {
      raise_exception(std::runtime_error, "System::create_dir: " << directory << ": " << ec.message());
    }
    else
    {
      log_info("Successfully created: {}", directory);
    }
  }
#else
  if (!CreateDirectory(directory.c_str(), nullptr))
  {
    DWORD dwError = GetLastError();
    if (dwError == ERROR_ALREADY_EXISTS)
    {
    }
    else if (dwError == ERROR_PATH_NOT_FOUND)
    {
      raise_exception(std::runtime_error,
                      "CreateDirectory: " << directory <<
                      ": One or more intermediate directories do not exist; this function will only create the final directory in the path.");
    }
    else
    {
      raise_exception(std::runtime_error,
                      "CreateDirectory: " << directory << ": failed with error " << std::to_string(dwError));
    }
  }
  else
  {
    log_info("Successfully created: {}", directory);
  }
#endif
}

namespace {

std::string find_userdir()
{
#ifdef WIN32
  std::string tmpstr;
  char* appdata  = getenv("APPDATA");
  if (appdata)
  {
    tmpstr = std::string(appdata) + "/Pingus-0.8/";
    for (size_t pos = tmpstr.find('\\', 0); pos != std::string::npos; pos = tmpstr.find('\\', 0))
      tmpstr[pos] = '/';
  }
  else
  {
    tmpstr = "user/";
  }

  return tmpstr;

#elif defined(__APPLE__)
  char* homedir = getenv("HOME");

  if (homedir)
  {
    return std::string(homedir) + "/Library/Application Support/pingus-0.8/";
  }
  else
  {
    raise_exception(std::runtime_error, "Environment variable $HOME not set, fix that and start again.");
  }

#elif defined(__EMSCRIPTEN__)
  // Persistent IDBFS mount can be layered later.
  return "/pingus-user/";
#elif defined(ANDROID)
  // App-private internal storage (writable). Root paths like /pingus-user/
  // are not creatable on device and caused init_directories() to throw,
  // which made SDL_main return immediately with no visible UI.
  if (char const* internal = SDL_GetAndroidInternalStoragePath())
  {
    return std::string(internal) + "/pingus/";
  }
  raise_exception(std::runtime_error, "SDL_GetAndroidInternalStoragePath returned null");
#elif defined(PINGUS_NO_XDGCPP)
  // R36S / other embedded Linux without xdgcpp: XDG-ish path under $HOME.
  if (char const* homedir = getenv("HOME"))
  {
    if (homedir[0] != '\0')
    {
      return std::string(homedir) + "/.config/pingus-0.8/";
    }
  }
  raise_exception(std::runtime_error, "Environment variable $HOME not set, fix that and start again.");
#else
  return (xdg::config().home() / "pingus-0.8/").string();
#endif
}

#ifdef PINGUS_XDG_PROFILE
// Earlier 0.8 builds kept the whole profile under XDG_CONFIG_HOME.
// Publish each complete directory at once, even across filesystems.
void import_directory(std::filesystem::path const& source,
                      std::filesystem::path const& destination)
{
  namespace fs = std::filesystem;
  if (fs::exists(fs::symlink_status(destination)) || !fs::is_directory(source))
    return;

  if (fs::is_symlink(source))
  {
    fs::create_directory_symlink(fs::canonical(source), destination);
    return;
  }

  // Avoid copying into ourselves if custom XDG roots overlap.
  auto const relative = fs::relative(destination.parent_path(), source);
  if (!relative.empty() && *relative.begin() != "..")
    raise_error("Profile destination inside " << source);

  auto staging = (destination.parent_path() / ".import-XXXXXX").string();
  if (!mkdtemp(staging.data()))
    raise_error("Cannot create " << staging << ": " << strerror(errno));

  try
  {
    fs::copy(source, staging, fs::copy_options::recursive | fs::copy_options::copy_symlinks);
    fs::rename(staging, destination);
    log_info("Imported {} into {}", source.string(), destination.string());
  }
  catch (...)
  {
    std::error_code ec;
    fs::remove_all(staging, ec);
    throw;
  }
}
#endif

} // namespace

UserDirectories
UserDirectories::create(std::string const& userdir)
{
  auto root = userdir.empty() ? find_userdir() : userdir;
  if (root.back() != '/')
    root += '/';

  UserDirectories dirs{root, root, root, root + "cache/"};
#ifdef PINGUS_XDG_PROFILE
  if (userdir.empty())
  {
    dirs.data = (xdg::data().home() / "pingus-0.8/").string();
    dirs.state = (xdg::state().home() / "pingus-0.8/").string();
    dirs.cache = (xdg::cache().home() / "pingus-0.8/").string();
  }
#endif

  System::create_dir(dirs.config);
  System::create_dir(dirs.data);
  System::create_dir(dirs.state);
  System::create_dir(dirs.cache);

  auto const prepare = [&](std::string const& base, char const* name) {
#ifdef PINGUS_XDG_PROFILE
    if (base != dirs.config)
      import_directory(dirs.config + name, base + name);
#endif
    System::create_dir(base + name + "/");
  };
  for (auto const* name : {"levels", "themes", "savegames", "images", "demos", "screenshots"})
    prepare(dirs.data, name);
  prepare(dirs.state, "backup");
  System::create_dir(dirs.state + "backup/recovery");
  System::create_dir(dirs.data + "levels/dist");
  return dirs;
}

void
System::init_directories(std::string const& userdir)
{
  directories = UserDirectories::create(userdir);
}

/** Returns the username of the current user or an empty string */
std::string
System::get_username()
{
  if (default_username.empty())
  {
    char* username = getenv("USERNAME");

    if (username)
      return std::string(username);
    else
      return "";
  }
  else
  {
    return default_username;
  }
}

/** Returns the EMail of the user or an empty string */
std::string
System::get_email()
{
  if (default_email.empty())
  {
    char* email = getenv("EMAIL");

    if (email)
      // FIXME: $EMAIL contains the complete from header, not only
      // the email address
      return std::string(email);
    else
      return "";
  }
  else
  {
    return default_email;
  }
}

std::string
System::get_language()
{
#ifdef WIN32
  char* lang_c = getenv("LC_MESSAGES");
#else
  char* lang_c = setlocale(LC_MESSAGES, nullptr);
#endif
  std::string lang;

  if (lang_c)
  {
    lang = lang_c;
  }

  if (lang.empty() || lang == "C")
  {
    lang_c = getenv("LANG");
    if (lang_c)
    {
      lang = lang_c;
    }
  }

  if (lang.empty() || lang == "C")
  {
#ifndef __APPLE__
    return globals::default_language;
#else /* on Mac OS X we get "C" if launched using Finder, so we ask the OS for the language */
    /* Note: this is used as last resort to allow the use of LANG when starting via Terminal */
    CFArrayRef preferred_languages = CFLocaleCopyPreferredLanguages();
    //CFShow(preferred_languages);
    CFStringRef language = (CFStringRef)CFArrayGetValueAtIndex(preferred_languages, 0 /* most important language */);
    //CFShow(language);
    CFRelease(preferred_languages);
    CFStringRef substring = CFStringCreateWithSubstring(NULL, language, CFRangeMake(0, 2));
    CFRelease(language);
    char buff[3];
    CFStringGetCString(substring, buff, 3, kCFStringEncodingUTF8);
    CFRelease(substring);
    lang = buff;
    return lang;
#endif
  }
  else
  {
    return lang.substr(0, 2);
  }
}

std::string
System::checksum(Pathname const& pathname)
{
  return checksum(pathname.get_sys_path());
}

/** Read file and create a checksum and return it */
std::string
System::checksum(std::string const& filename)
{ // FIXME: Replace sys with SHA1 or MD5 or so
  long int checksum = 0;

#ifdef ANDROID
  {
    std::string data = read_file(filename);
    if (data.empty() && !exist(filename))
    {
      log_error("System::checksum: Couldn't open file: {}", filename);
      return "";
    }
    for (size_t i = 0; i < data.size(); ++i)
      checksum = checksum * 17 + static_cast<unsigned char>(data[i]);
  }
#else
  FILE* in;
  size_t bytes_read;
  char buffer[4096];
  in = fopen(filename.c_str(), "r");

  if (!in)
  {
    log_error("System::checksum: Couldn't open file: {}", filename);
    return "";
  }

  do
  {
    bytes_read = fread(buffer, sizeof (char), 4096, in);

    if (bytes_read != 4096 && !feof(in))
    {
      raise_exception(std::runtime_error, "System:checksum: file read error");
    }

    for (size_t i=0; i < bytes_read; ++i)
      checksum = checksum * 17 + buffer[i];
  }
  while (bytes_read != 0);

  fclose (in);
#endif

  std::ostringstream str;
  str << checksum;
  return str.str();
}

uint64_t
System::get_mtime(std::string const& filename)
{
#ifndef WIN32

  struct stat stat_buf;
  if (stat(filename.c_str(), &stat_buf) == 0)
    return static_cast<uint64_t>(stat_buf.st_mtime);
  else
    return 0;

#else

  struct _stat stat_buf;
  if (_stat(filename.c_str(), &stat_buf) == 0)
    return stat_buf.st_mtime;
  else
    return 0;

#endif
}

std::string
System::realpath(std::string const& pathname)
{
  std::string fullpath;

#ifdef WIN32
  std::string drive;
  if (pathname.size() > 2 && pathname[1] == ':' && pathname[2] == '/')
  {
    // absolute path on Win32
    drive = pathname.substr(0, 2);
    fullpath = pathname.substr(2);
  }
#else
  if (!pathname.empty() && pathname[0] == '/')
  {
    // absolute path on Linux
    fullpath = pathname;
  }
#endif
  else
  {
    // relative path
    char* cwd = getcwd(nullptr, 0);
    if (!cwd)
    {
      log_error("System::realpath: Error: couldn't getcwd()");
      return pathname;
    }
    else
    {
#ifdef WIN32
      // unify directory separator to '/'
      for (char *p = cwd; *p; ++p)
      {
        if (*p == '\\')
          *p = '/';
      }
      drive.assign(cwd, 2);
      fullpath = Pathname::join(std::string(cwd+2), pathname);
#else
      fullpath = Pathname::join(std::string(cwd), pathname);
#endif
      free(cwd);
    }
  }

#ifdef WIN32
  return drive + normalize_path(fullpath);
#else
  return normalize_path(fullpath);
#endif
}

namespace {

void handle_directory(std::string const& dir, int& skip, std::string& result)
{
  if (dir.empty() || dir == ".")
  {
    // ignore
  }
  else if (dir == "..")
  {
    skip += 1;
  }
  else
  {
    if (skip == 0)
    {
      if (result.empty())
      {
        result.append(dir);
      }
      else
      {
        result.append("/");
        result.append(dir);
      }
    }
    else
    {
      skip -= 1;
    }
  }
}

} // namespaces

std::string
System::normalize_path(std::string const& path)
{
  if (path.empty())
  {
    return std::string();
  }
  else
  {
    bool absolute = false;
    if (path[0] == '/')
    {
      absolute = true;
    }

    std::string result;
    result.reserve(path.size());

    std::string::const_reverse_iterator last_slash = path.rbegin();
    int skip = 0;

    for(std::string::const_reverse_iterator i = path.rbegin(); i != path.rend(); ++i)
    {
      if (*i == '/')
      {
        std::string dir(last_slash, i);

        handle_directory(dir, skip, result);

        last_slash = i+1;
      }
    }

    // relative path name
    if (last_slash != path.rend())
    {
      std::string dir(last_slash, path.rend());
      handle_directory(dir, skip, result);
    }

    if (!absolute)
    {
      for(int i = 0; i < skip; ++i)
      {
        if (i == skip - 1)
        {
          if (result.empty())
          {
            result.append("..");
          }
          else
          {
            result.append("/..");
          }
        }
        else
        {
          result.append("../");
        }
      }
    }
    else // if (absolute)
    {
      result += "/";
    }

    std::reverse(result.begin(), result.end());
    return result;
  }
}

namespace {

// Open exclusively in the destination directory. A stale temporary file
// from an interrupted save must never be truncated or followed as a link.
int open_temporary_file(std::filesystem::path const& target, std::filesystem::path& temporary)
{
  static std::atomic<unsigned int> sequence{0};
#ifdef _WIN32
  auto const pid = GetCurrentProcessId();
#else
  auto const pid = getpid();
  struct stat st{};
  mode_t const mode = stat(target.c_str(), &st) == 0 ? st.st_mode & 0777 : 0666;
#endif

  for (int attempt = 0; attempt < 100; ++attempt)
  {
    temporary = target.parent_path() / (".pingus-" + std::to_string(pid) + "-" +
                                        std::to_string(sequence++) + ".tmp");
    if (temporary == target)
      continue;

#ifdef _WIN32
    int const fd = _wopen(temporary.c_str(), _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY,
                          _S_IREAD | _S_IWRITE);
#else
    int const fd = open(temporary.c_str(), O_WRONLY | O_CREAT | O_EXCL, mode);
#endif
    if (fd >= 0)
      return fd;
    if (errno != EEXIST)
      throw std::system_error(errno, std::generic_category(), target.string());
  }
  raise_error("Cannot allocate a temporary file for " << target);
}

// Always close the descriptor, preserving the first error. A successful
// write can be short and a delayed write error can surface only at close.
int write_and_close(int fd, std::string const& content)
{
  int error = 0;
  size_t offset = 0;
  while (offset < content.size())
  {
    auto const size = static_cast<unsigned int>(std::min<size_t>(content.size() - offset, 1024 * 1024));
#ifdef _WIN32
    auto const count = _write(fd, content.data() + offset, size);
#else
    auto const count = write(fd, content.data() + offset, size);
#endif
    if (count < 0 && errno == EINTR)
      continue;
    if (count <= 0)
    {
      error = count == 0 ? EIO : errno;
      break;
    }
    offset += static_cast<size_t>(count);
  }
#ifdef _WIN32
  int const result = _close(fd);
#else
  int const result = close(fd);
#endif
  return error ? error : (result < 0 ? errno : 0);
}

} // namespace

void
System::write_file(std::string const& filename, std::string const& content)
{
  log_debug("writing {}", filename);
  std::filesystem::path const target(filename);
  std::filesystem::path temporary;
  int const fd = open_temporary_file(target, temporary);
  std::error_code error(write_and_close(fd, content), std::generic_category());
  if (!error)
  {
#ifdef _WIN32
    if (!MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
      error = std::error_code(static_cast<int>(GetLastError()), std::system_category());
#else
    std::filesystem::rename(temporary, target, error);
#endif
  }

  if (error)
  {
    std::error_code cleanup;
    std::filesystem::remove(temporary, cleanup);
    if (cleanup)
      log_warn("Cannot remove {}: {}", temporary.string(), cleanup.message());
    throw std::system_error(error, filename);
  }
}

std::string
System::read_file(std::string const& filename)
{
#ifdef ANDROID
  SDL_IOStream* io = SDL_IOFromFile(filename.c_str(), "rb");
  if (!io) {
    raise_exception(std::runtime_error, "System::read_file: " << filename << ": " << SDL_GetError());
  }
  std::string out;
  char chunk[4096];
  size_t got;
  while ((got = SDL_ReadIO(io, chunk, sizeof(chunk))) > 0) {
    out.append(chunk, got);
  }
  SDL_CloseIO(io);
  return out;
#else
  std::ifstream in(filename, std::ios::binary);
  if (!in) {
    raise_exception(std::runtime_error, "System::read_file: couldn't open " << filename);
  }
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
#endif
}

} // namespace pingus

/* EOF */
