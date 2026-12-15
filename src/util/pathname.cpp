// Pingus - A free Lemmings clone
// Copyright (C) 2007 Ingo Ruhnke <grumbel@gmail.com>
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

#include "util/pathname.hpp"

#include <assert.h>
#include <algorithm>
#include <ostream>
#include <set>

#include <logmich/log.hpp>

#include "pingus/path_manager.hpp"
#include "util/system.hpp"

namespace pingus {

Pathname Pathname::tmpfile(std::string const& /* prefix */)
{
  assert(false && "unimplemented");
  return Pathname();
}

std::string
Pathname::join(std::string const& lhs, std::string const& rhs)
{
  if (lhs.empty())
  {
    return rhs;
  }
  else
  {
    if (*lhs.rbegin() == '/')
    {
      return lhs + rhs;
    }
    else
    {
      return lhs + "/" + rhs;
    }
  }
}

Pathname::Pathname() :
  pathname(),
  type(INVALID)
{
}

Pathname::Pathname(std::string const& pathname_, Type type_)
  : pathname(pathname_), type(type_)
{
}

std::string
Pathname::get_sys_path() const
{
  switch(type)
  {
    case SYSTEM_PATH:
      return pathname;

    case DATA_PATH:
      return g_path_manager.complete(pathname);

    case INVALID:
      return "";

    default:
      assert(false && "Never reached");
  }
  return "";
}

std::string
Pathname::get_raw_path() const
{
  return pathname;
}

Pathname::Type
Pathname::get_type() const
{
  return type;
}

bool
Pathname::empty() const
{
  return (type == INVALID);
}

bool
Pathname::exist() const
{
  return System::exist(get_sys_path());
}

uint64_t
Pathname::mtime() const
{
  return System::get_mtime(get_sys_path());
}

std::string
Pathname::str() const
{
  switch(type)
  {
    case Pathname::INVALID:
      return "invalid://" + pathname;

    case Pathname::DATA_PATH:
      return "datadir://" + pathname;

    case Pathname::SYSTEM_PATH:
      return "system://" + pathname;

    default:
      assert(false && "never reached");
  }
  return std::string();
}

bool
Pathname::absolute() const
{
  return !pathname.empty() && pathname[0] == '/';
}

std::vector<Pathname>
Pathname::opendir(std::string_view suffix) const
{
  switch(get_type())
  {
    case Pathname::INVALID:
      return std::vector<Pathname>();

    case Pathname::DATA_PATH: {
      // collect all paths
      std::vector<std::string> paths;
      {
        paths.push_back(g_path_manager.get_path());
        auto lst = g_path_manager.get_paths();
        paths.insert(paths.end(), lst.begin(), lst.end());
      }

      std::set<Pathname> result;
      for(auto p = paths.begin(); p != paths.end(); ++p)
      {
        std::string path = Pathname::join(*p, pathname);
        try
        {
          System::Directory lst = System::opendir(path);
          for(auto it = lst.begin(); it != lst.end(); ++it)
          {
            if (it->name.ends_with(suffix))
            {
              result.emplace(Pathname::join(pathname, it->name), Pathname::DATA_PATH);
            }
          }
        }
        catch(std::exception const& err)
        {
          log_info("{}", err.what());
        }
      }
      return std::vector<Pathname>(result.begin(), result.end());
    }

    case Pathname::SYSTEM_PATH: {
      std::vector<Pathname> result;
      try
      {
        auto lst = System::opendir(pathname);
        for(auto it = lst.begin(); it != lst.end(); ++it)
        {
          if (it->name.ends_with(suffix))
          {
            result.emplace_back(it->name, Pathname::SYSTEM_PATH);
          }
        }
      }
      catch(std::exception const& err)
      {
        log_info("{}", err.what());
      }
      return result;
    }
  }

  return std::vector<Pathname>();
}

void
Pathname::opendir_recursive(std::vector<Pathname>& result) const
{
  switch(get_type())
  {
    case Pathname::INVALID:
      break;

    case Pathname::DATA_PATH: {
      // collect all paths
      std::vector<std::string> paths;
      {
        paths.push_back(g_path_manager.get_path());
        auto lst = g_path_manager.get_paths();
        paths.insert(paths.end(), lst.begin(), lst.end());

        // normalize all paths
        std::transform(paths.begin(), paths.end(),
                       paths.begin(), System::normalize_path);
      }

      for(auto p = paths.begin(); p != paths.end(); ++p)
      {
        std::string path = Pathname::join(*p, pathname);

        auto lst = System::opendir_recursive(path);
        for(auto it = lst.begin(); it != lst.end(); ++it)
        {
          // With an empty datadir (Android assets root), *p is "" and
          // substr(p->size()+1) wrongly drops the first character
          // ("images/foo" → "mages/foo"), so the resource index stayed empty
          // and the editor saw no groundpieces.
          std::string relative;
          if (p->empty())
          {
            relative = *it;
          }
          else if (it->size() > p->size() &&
                   it->compare(0, p->size(), *p) == 0 &&
                   (*it)[p->size()] == '/')
          {
            relative = it->substr(p->size() + 1);
          }
          else
          {
            relative = *it;
          }
          result.push_back(Pathname(relative, Pathname::DATA_PATH));
        }
      }
      break;
    }

    case Pathname::SYSTEM_PATH: {
      auto lst = System::opendir_recursive(pathname);
      for(auto it = lst.begin(); it != lst.end(); ++it)
      {
        result.push_back(Pathname(*it, Pathname::SYSTEM_PATH));
      }
      break;
    }
  }
}

std::vector<Pathname>
Pathname::opendir_recursive() const
{
  std::vector<Pathname> result;
  opendir_recursive(result);
  std::sort(result.begin(), result.end());
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

std::ostream& operator<< (std::ostream& os, Pathname const& p)
{
  switch(p.get_type())
  {
    case Pathname::INVALID:
      return os << "invalid://" << p.get_raw_path();

    case Pathname::DATA_PATH:
      return os << "datadir://" << p.get_raw_path();

    case Pathname::SYSTEM_PATH:
      return os << "system://" << p.get_raw_path();

    default:
      assert(false && "never reached");
  }
  return os;
}

bool
Pathname::has_extension(std::string const& ext) const
{
  return pathname.ends_with(ext);
}

bool
Pathname::operator<(Pathname const& rhs) const
{
  if (type < rhs.type)
  {
    return true;
  }
  else if (type > rhs.type)
  {
    return false;
  }
  else
  {
#pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
    return pathname < rhs.pathname; // NOLINT
  }
}

bool
Pathname::operator==(Pathname const& rhs) const
{
  return type == rhs.type && pathname == rhs.pathname;
}

} // namespace pingus

/* EOF */
