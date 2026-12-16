#include <gtest/gtest.h>

#include "strut/utf8.hpp"

TEST(UTF8Test, length)
{
  EXPECT_EQ(strut::utf8::length("hello"), 5);
  EXPECT_EQ(strut::utf8::length(reinterpret_cast<char const*>(u8"hällö")), 5);
}

TEST(UTF8Test, iterate_bounded_view)
{
  // The byte following the view is another UTF-8 continuation byte.
  strut::utf8::iterator it(std::string_view("🐧\x80", 4));
  ASSERT_TRUE(it.next());
  EXPECT_EQ(*it, 0x1f427u);
  EXPECT_FALSE(it.next());
  EXPECT_EQ(it.get_index(), 4u);
  EXPECT_FALSE(it.next());

  strut::utf8::iterator truncated(std::string_view("🐧", 1));
  ASSERT_TRUE(truncated.next());
  EXPECT_EQ(*truncated, 0xfffdu);
  EXPECT_FALSE(truncated.next());
  EXPECT_FALSE(strut::utf8::iterator({}).next());
}

/* EOF */
