// SPDX-FileCopyrightText: 2026 Ingo Ruhnke
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <SDL3/SDL.h>

#include "pingus/community_client.hpp"

namespace pingus {
namespace {

struct Reply
{
  int replies = 0;
  std::string value;
  std::string error;
};

// Stand-in helper: /bin/sh reads the request from its standard input.
Reply run(std::string const& script, CommunityClient::Fields const& fields = {})
{
  CommunityClient client({"/bin/sh", "-c", script});
  Reply result;
  client.request("test", fields,
                 [&](ReaderMapping const& reply) { ++result.replies; reply.read("value", result.value); },
                 [&](std::string const& error) { ++result.replies; result.error = error; });
  for (int i = 0; client.busy() && i < 1000; ++i)
  {
    client.update();
    SDL_Delay(5);
  }
  EXPECT_FALSE(client.busy());
  return result;
}

TEST(CommunityClientTest, passes_fields_and_reads_the_reply)
{
  auto const result = run("read -r a; read -r b; read -r c && exit 1; echo \"(pingus-community (value \\\"$a $b\\\"))\"",
                          {{"name", "a=b $HOME"}});
  EXPECT_EQ(result.replies, 1);
  EXPECT_EQ(result.error, "");
  EXPECT_EQ(result.value, "command=test name=a=b $HOME");
}

TEST(CommunityClientTest, reports_each_failure_once)
{
  EXPECT_EQ(run("echo '(pingus-community (error \"no relay\"))'").error, "no relay");
  for (auto const* script : {"exit 1", "echo '(pingus-community'", "echo '(other)'",
                             "head -c 3000000 /dev/zero"})
  {
    auto const result = run(script);
    EXPECT_EQ(result.replies, 1) << script;
    EXPECT_FALSE(result.error.empty()) << script;
  }
}

TEST(CommunityClientTest, reports_a_missing_helper_and_rejects_line_breaks)
{
  CommunityClient client({"/nonexistent/helper"});
  std::string error;
  auto const ignore = [](ReaderMapping const&) {};
  auto const keep = [&](std::string const& text) { error = text; };
  client.request("test", {}, ignore, keep);
  EXPECT_FALSE(client.busy());
  EXPECT_FALSE(error.empty());
  EXPECT_THROW(client.request("test", {{"name", "a\ncommand=b"}}, ignore, keep), std::invalid_argument);
}

TEST(CommunityClientTest, cancel_stops_the_helper_silently)
{
  CommunityClient client({"/bin/sh", "-c", "exec sleep 60"});
  int calls = 0;
  client.request("test", {}, [&](ReaderMapping const&) { ++calls; }, [&](std::string const&) { ++calls; });
  EXPECT_TRUE(client.busy());
  auto const start = SDL_GetTicks();
  client.cancel();
  client.update();
  EXPECT_LT(SDL_GetTicks() - start, 5000u);
  EXPECT_FALSE(client.busy());
  EXPECT_EQ(calls, 0);
}

} // namespace
} // namespace pingus
