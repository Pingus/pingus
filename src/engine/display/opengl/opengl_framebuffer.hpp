//  Pingus - A free Lemmings clone
//  Copyright (C) 2008 Ingo Ruhnke <grumbel@gmail.com>
//
//  This program is free software: you can redistribute it and/or modify
//  it under the terms of the GNU General Public License as published by
//  the Free Software Foundation, either version 3 of the License, or
//  (at your option) any later version.

#ifndef HEADER_PINGUS_ENGINE_DISPLAY_OPENGL_OPENGL_FRAMEBUFFER_HPP
#define HEADER_PINGUS_ENGINE_DISPLAY_OPENGL_OPENGL_FRAMEBUFFER_HPP

#include <memory>
#include <vector>

#include <SDL3/SDL.h>

#include "engine/display/framebuffer.hpp"
#include "engine/display/opengl/opengl_program.hpp"

namespace pingus {

class SDLWindow;

class OpenGLFramebuffer : public Framebuffer
{
private:
  friend class OpenGLFrameLayer;
  SDL_Window* m_window;
  std::unique_ptr<SDL_GLContextState, decltype(&SDL_GL_DestroyContext)> m_glcontext;
  std::vector<geom::irect> cliprect_stack;

  OpenGLPrograms m_programs;
  float m_mvp[16];
  int m_width;
  int m_height;

#if !PINGUS_GL_ES
  GLuint m_vao;
#endif
  GLuint m_vbo;

  void set_ortho(int width, int height);
  void draw_arrays(GLenum mode, float const* interleaved, int vertex_count, bool textured);

public:
  OpenGLFramebuffer();
  ~OpenGLFramebuffer() override;

  FramebufferSurface create_surface(Surface const& surface) override;

  std::unique_ptr<FrameLayer> capture_layer(DrawingContext& source) override;
  Surface make_screenshot() const override;

  bool initialize(SDLWindow& window);
  void resize(geom::isize const& size) override;
  void flip() override;

  void push_cliprect_pixels(geom::irect const&) override;
  void pop_cliprect() override;

  void draw_surface_blits(FramebufferSurface const& src,
                          SurfaceBlit const* blits, std::size_t count) override;

  void draw_line_pixels(geom::ipoint const& pos1, geom::ipoint const& pos2, Color const& color) override;

  void draw_rect_pixels(geom::irect const& rect, Color const& color) override;
  void fill_rect_pixels(geom::irect const& rect, Color const& color) override;

  geom::isize get_size() const override;

private:
  OpenGLFramebuffer(OpenGLFramebuffer const&);
  OpenGLFramebuffer & operator=(OpenGLFramebuffer const&);
};

} // namespace pingus

#endif

/* EOF */
