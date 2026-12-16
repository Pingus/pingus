// SPDX-FileCopyrightText: 2026 Ingo Ruhnke <grumbel@gmail.com>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <cmath>
#include <iostream>
#include <string_view>

#include <SDL3/SDL.h>

#include "engine/display/display.hpp"
#include "engine/display/drawing_context.hpp"
#include "engine/display/framebuffer.hpp"
#include "engine/display/surface.hpp"
#include "pingus/path_manager.hpp"

namespace {

using namespace pingus;

bool matches(Surface const& image, int x, int y, Color expected)
{
  if (!image) return false;
  auto const c = image.get_pixel(x, y);
  if (std::abs(c.r - expected.r) <= 2 && std::abs(c.g - expected.g) <= 2 &&
      std::abs(c.b - expected.b) <= 2)
    return true;
  std::cerr << "Unexpected RGB at (" << x << ", " << y << ") = "
            << +c.r << ", " << +c.g << ", " << +c.b << '\n';
  return false;
}

bool check(Framebuffer& fb, bool erase)
{
  // Use asymmetric colors and a non-power-of-two target so a flipped
  // image or a wrong texture extent is visible in the samples.
  Color const red(255, 0, 0);
  Color const green(0, 255, 0);
  Color const blue(0, 0, 255);
  geom::irect const area(fb.get_size());
  DrawingContext source(area);
  source.fill_screen(red);
  source.draw_fillrect({0, 240, 640, 480}, green);
  auto layer = fb.capture_layer(source);
  if (!layer) return false;
  source.clear();

  auto render = [&](FrameLayer::Effect effect, float progress) {
    fb.fill_rect(area, blue);
    layer->composite(effect, progress);
    return fb.make_screenshot();
  };

  auto const initial = render(FrameLayer::Effect::Fade, 0.f);
  if (!matches(initial, 10, 10, red) || !matches(initial, 639, 479, green)) return false;
  auto const middle = render(FrameLayer::Effect::Fade, 0.5f);
  if (!matches(middle, 50, 20, {128, 0, 128}) ||
      !matches(middle, 610, 460, {0, 128, 128})) return false;
  if (erase)
  {
    auto const wipe = render(FrameLayer::Effect::Erase, 0.5f);
    if (!matches(wipe, 50, 20, blue) || !matches(wipe, 610, 460, green)) return false;
  }
  auto const final = render(FrameLayer::Effect::Erase, 1.f);
  return matches(final, 1, 1, blue) && matches(final, 639, 479, blue);
}

} // namespace

int main(int argc, char** argv)
{
  using namespace pingus;
  bool const gl = argc < 2 || std::string_view(argv[1]) == "opengl";
  if (!SDL_Init(SDL_INIT_VIDEO)) return 1;
  g_path_manager.set_path("data/");
  bool const ok = Display::create_window(gl ? FramebufferType::OPENGL : FramebufferType::SDL,
                                         {640, 480}, false, false) &&
                  check(*Display::get_framebuffer(), gl);
  Display::shutdown();
  SDL_Quit();
  return ok ? 0 : 1;
}
