// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtest/gtest.h>

#include <functional>

#include "engine/screen/screen_stack.hpp"
#include "engine/screen/screen_transition.hpp"

namespace pingus {
namespace {

struct TestScreen : Screen
{
  TestScreen() : Screen({640, 480}) {}

  int starts = 0;
  int checkpoints = 0;
  int suspends = 0;
  int inputs = 0;
  int updates = 0;
  std::function<void()> action;

  void on_checkpoint() override { ++checkpoints; }
  void on_startup() override { ++starts; }
  void on_suspend() override { ++suspends; }
  void draw(DrawingContext&) override {}
  void update(float) override { ++updates; }
  void update_input(input::Event const&) override
  {
    ++inputs;
    if (action) action();
  }
};

TEST(ScreenStackTest, overlay_owns_input_and_simulation)
{
  ScreenStack stack({800, 600});
  auto game = std::make_shared<TestScreen>();
  auto options = std::make_shared<TestScreen>();
  stack.push(game);
  game->action = [&]{ stack.push(options); };
  auto const click = input::makeButtonEvent(0, input::BUTTON_PRESSED);
  stack.update(0.1f, {click, click});
  EXPECT_EQ(game->inputs, 1);
  EXPECT_EQ(game->suspends, 1);
  EXPECT_EQ(options->inputs, 0);
  EXPECT_EQ(options->updates, 0);
  stack.checkpoint();
  EXPECT_EQ(game->checkpoints, 1);
  EXPECT_EQ(options->checkpoints, 1);
  stack.resize({1200, 900});
  stack.update(0.1f, {click});
  EXPECT_EQ(game->updates, 0);
  EXPECT_EQ(options->inputs, 1);
  EXPECT_EQ(options->updates, 1);
  EXPECT_EQ(game->get_size(), Size(800, 600));
  stack.pop();
  EXPECT_EQ(game->starts, 2);
  EXPECT_EQ(game->get_size(), Size(1200, 900));
  stack.update(0.1f, {});
  EXPECT_EQ(game->updates, 1);
}

TEST(ScreenStackTest, replacing_from_callback_keeps_screen_alive_until_return)
{
  ScreenStack stack({800, 600});
  auto first = std::make_shared<TestScreen>();
  std::weak_ptr<TestScreen> previous(first);
  first->action = [&]{
    stack.replace(std::make_shared<TestScreen>());
    EXPECT_FALSE(previous.expired());
  };
  stack.push(std::move(first));
  stack.update(0.1f, {input::makeButtonEvent(0, input::BUTTON_PRESSED)});
  EXPECT_TRUE(previous.expired());
  EXPECT_EQ(stack.size(), 1u);
  stack.clear();
  stack.update(0.1f, {});
  EXPECT_FALSE(stack.current());
}

TEST(ScreenTransitionTest, advances_only_on_frame_ticks_and_releases_layer)
{
  struct Recorder final : FrameLayer
  {
    mutable float last = -1.f;
    void composite(Effect effect, float progress) const override
    {
      EXPECT_EQ(effect, Effect::Erase);
      last = progress;
    }
  };

  ScreenTransition transition;
  auto layer = std::make_unique<Recorder>();
  auto* recorder = layer.get();
  transition.start(std::move(layer), FrameLayer::Effect::Erase);
  transition.draw();
  EXPECT_EQ(recorder->last, 0.f);
  transition.advance(0.2f);
  transition.draw();
  transition.draw();
  EXPECT_EQ(recorder->last, 0.5f);
  transition.advance(0.2f);
  EXPECT_FALSE(transition.active());
  transition.start({}, FrameLayer::Effect::Fade);
  EXPECT_FALSE(transition.active());
  transition.start(std::make_unique<Recorder>(), FrameLayer::Effect::Fade);
  transition.cancel();
  EXPECT_FALSE(transition.active());
}

} // namespace
} // namespace pingus
