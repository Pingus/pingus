//  Pingus - A free Lemmings clone
//  Copyright (C) 2008 Ingo Ruhnke <grumbel@gmail.com>
//
//  Shader-based path shared by OpenGL 3.3 Core and OpenGL ES 2.0.

#include "engine/display/opengl/opengl_framebuffer.hpp"

#include <SDL3/SDL.h>
#include "engine/display/drawing_context.hpp"
#include "engine/display/sdl_window.hpp"
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <iostream>

#include <logmich/log.hpp>

#include "util/print.hpp"

#include "engine/display/opengl/opengl_framebuffer_surface_impl.hpp"
#include "math/color.hpp"
#include "util/pathname.hpp"
#include "util/raise_exception.hpp"

namespace pingus {

namespace {

void mat4_ortho(float* out, float left, float right, float bottom, float top, float znear, float zfar)
{
  std::memset(out, 0, sizeof(float) * 16);
  out[0] = 2.0f / (right - left);
  out[5] = 2.0f / (top - bottom);
  out[10] = -2.0f / (zfar - znear);
  out[12] = -(right + left) / (right - left);
  out[13] = -(top + bottom) / (top - bottom);
  out[14] = -(zfar + znear) / (zfar - znear);
  out[15] = 1.0f;
}

} // namespace

class OpenGLFrameLayer final : public FrameLayer
{
public:
  explicit OpenGLFrameLayer(OpenGLFramebuffer& target) : m_target(target)
  {
    glGenTextures(1, &m_texture);
  }

  ~OpenGLFrameLayer() override
  {
    glDeleteTextures(1, &m_texture);
  }

  bool capture(DrawingContext& source)
  {
    struct Binding
    {
      GLint previous = 0;
      GLuint fbo = 0;
      Binding()
      {
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
      }
      ~Binding()
      {
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previous));
        glDeleteFramebuffers(1, &fbo);
      }
    } binding;

    auto const size = m_target.get_size();
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size.width(), size.height(), 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    auto const status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (status != GL_FRAMEBUFFER_COMPLETE)
    {
      log_warn("Cannot capture {}x{} layer, framebuffer status {}", size.width(), size.height(), status);
      return false;
    }
    glClear(GL_COLOR_BUFFER_BIT);
    source.render(m_target, source.get_rect());
    return true;
  }

  void composite(Effect effect, float progress) const override
  {
    auto const& programs = m_target.m_programs;
    programs.layer.use();
    float const params[] = {progress, effect == Effect::Erase ? 1.f : 0.f, 0.f, 0.f};
    glUniform4fv(programs.layer_u_effect, 1, params);
    glUniform1i(programs.layer_u_tex, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_texture);
#if !PINGUS_GL_ES
    glBindVertexArray(m_target.m_vao);
#endif
    float const vertices[] = {-1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f};
    glBindBuffer(GL_ARRAY_BUFFER, m_target.m_vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STREAM_DRAW);
    auto const pos = static_cast<GLuint>(programs.layer_a_pos);
    glEnableVertexAttribArray(pos);
    glVertexAttribPointer(pos, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisableVertexAttribArray(pos);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
#if !PINGUS_GL_ES
    glBindVertexArray(0);
#endif
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
  }

private:
  OpenGLFramebuffer& m_target;
  GLuint m_texture = 0;
};

std::unique_ptr<FrameLayer>
OpenGLFramebuffer::capture_layer(DrawingContext& source)
{
  auto layer = std::make_unique<OpenGLFrameLayer>(*this);
  if (!layer->capture(source)) return {};
  return layer;
}

OpenGLFramebuffer::OpenGLFramebuffer() :
  m_window(nullptr),
  m_glcontext(nullptr, SDL_GL_DestroyContext),
  cliprect_stack(),
  m_programs(),
  m_mvp{},
  m_width(0),
  m_height(0),
#if !PINGUS_GL_ES
  m_vao(0),
#endif
  m_vbo(0)
{
}

OpenGLFramebuffer::~OpenGLFramebuffer()
{
  if (m_vbo)
    glDeleteBuffers(1, &m_vbo);
#if !PINGUS_GL_ES
  if (m_vao)
    glDeleteVertexArrays(1, &m_vao);
#endif
}

void
OpenGLFramebuffer::set_ortho(int width, int height)
{
  m_width = width;
  m_height = height;
  // Top-left origin, y grows down (same as classic glOrtho(0,w,h,0,-1,1)).
  mat4_ortho(m_mvp, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, -1.0f, 1.0f);
  glViewport(0, 0, width, height);
}

void
OpenGLFramebuffer::draw_arrays(GLenum mode, float const* interleaved, int vertex_count, bool textured)
{
  // interleaved: textured = x,y,u,v per vertex; solid = x,y per vertex
  int stride = textured ? 4 : 2;
  GLsizeiptr nbytes = static_cast<GLsizeiptr>(vertex_count * stride * static_cast<int>(sizeof(float)));

#if !PINGUS_GL_ES
  glBindVertexArray(m_vao);
#endif
  glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
  glBufferData(GL_ARRAY_BUFFER, nbytes, interleaved, GL_STREAM_DRAW);

  if (textured)
  {
    m_programs.textured.use();
    glUniformMatrix4fv(m_programs.textured_u_mvp, 1, GL_FALSE, m_mvp);
    glUniform1i(m_programs.textured_u_tex, 0);
    float white[4] = {1.f, 1.f, 1.f, 1.f};
    glUniform4fv(m_programs.textured_u_color, 1, white);

    glEnableVertexAttribArray(static_cast<GLuint>(m_programs.textured_a_pos));
    glVertexAttribPointer(static_cast<GLuint>(m_programs.textured_a_pos), 2, GL_FLOAT, GL_FALSE,
                          stride * sizeof(float), nullptr);
    glEnableVertexAttribArray(static_cast<GLuint>(m_programs.textured_a_uv));
    glVertexAttribPointer(static_cast<GLuint>(m_programs.textured_a_uv), 2, GL_FLOAT, GL_FALSE,
                          stride * sizeof(float), reinterpret_cast<void*>(sizeof(float) * 2));
  }
  else
  {
    m_programs.solid.use();
    glUniformMatrix4fv(m_programs.solid_u_mvp, 1, GL_FALSE, m_mvp);

    glEnableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
    glVertexAttribPointer(static_cast<GLuint>(m_programs.solid_a_pos), 2, GL_FLOAT, GL_FALSE,
                          stride * sizeof(float), nullptr);
  }

  glDrawArrays(mode, 0, vertex_count);

  if (textured)
  {
    glDisableVertexAttribArray(static_cast<GLuint>(m_programs.textured_a_pos));
    glDisableVertexAttribArray(static_cast<GLuint>(m_programs.textured_a_uv));
  }
  else
  {
    glDisableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  }

  glBindBuffer(GL_ARRAY_BUFFER, 0);
#if !PINGUS_GL_ES
  glBindVertexArray(0);
#endif
  glUseProgram(0);
}

FramebufferSurface
OpenGLFramebuffer::create_surface(Surface const& surface)
{
  return FramebufferSurface(new OpenGLFramebufferSurfaceImpl(surface.get_surface()));
}

Surface
OpenGLFramebuffer::make_screenshot() const
{
  geom::isize size = get_size();
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  std::unique_ptr<uint8_t[]> buffer(new uint8_t[static_cast<size_t>(size.width() * size.height() * 4)]);
  glReadPixels(0, 0, size.width(), size.height(), GL_RGBA, GL_UNSIGNED_BYTE, buffer.get());

  Surface screenshot(size.width(), size.height());
  uint8_t* op = screenshot.get_data();
  size_t pitch = static_cast<size_t>(screenshot.get_pitch());
  for (size_t y = 0; y < static_cast<size_t>(size.height()); ++y)
  {
    size_t src_y = static_cast<size_t>(size.height()) - 1 - y; // flip
    for (size_t x = 0; x < static_cast<size_t>(size.width()); ++x)
    {
      size_t si = (src_y * static_cast<size_t>(size.width()) + x) * 4;
      op[y * pitch + 4 * x + 0] = buffer[si + 0];
      op[y * pitch + 4 * x + 1] = buffer[si + 1];
      op[y * pitch + 4 * x + 2] = buffer[si + 2];
      op[y * pitch + 4 * x + 3] = buffer[si + 3];
    }
  }
  return screenshot;
}

bool
OpenGLFramebuffer::initialize(SDLWindow& window)
{
  // GL attribute sets to try. Mali/KMSDRM often rejects an over-specified config
  // (we used to set RGB888 + BUFFER_SIZE=32 with no alpha — R+G+B != 32, and that
  // mismatch is a known cause of "Could not create EGL window surface").
  // Minimal ES2 (profile + version + doublebuffer only) matches typical working
  // handheld SDL samples; richer configs are fallbacks.
  struct GlAttrSet {
    char const* name;
    void (*apply)();
  };

#if PINGUS_GL_ES
  auto apply_es_minimal = []() {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  };
  auto apply_es_rgb565 = []() {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 5);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 6);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 5);
  };
  auto apply_es_rgba8888 = []() {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
  };
  GlAttrSet attr_sets[] = {
    {"es2-minimal", apply_es_minimal},
    {"es2-rgb565", apply_es_rgb565},
    {"es2-rgba8888", apply_es_rgba8888},
  };
  print_err("OpenGLFramebuffer: requesting GLES 2.0 context");
#else
  auto apply_gl33 = []() {
    SDL_GL_ResetAttributes();
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  };
  GlAttrSet attr_sets[] = {
    {"gl33-core", apply_gl33},
  };
  print_err("OpenGLFramebuffer: requesting OpenGL 3.3 core context");
#endif
  for (auto const& attributes : attr_sets)
  {
    attributes.apply();
    print_err("OpenGLFramebuffer: GL attrs [{}]", attributes.name);
#if PINGUS_GL_ES && !defined(ANDROID)
    constexpr bool allow_windowed_fallback = true;
#else
    constexpr bool allow_windowed_fallback = false;
#endif
    if (window.open(SDL_WINDOW_OPENGL, allow_windowed_fallback))
      break;
  }
  m_window = window.handle();
  if (!m_window)
    return false;

  m_glcontext.reset(SDL_GL_CreateContext(m_window));
  if (!m_glcontext)
  {
    print_err("OpenGLFramebuffer: SDL_GL_CreateContext FAILED: {}", SDL_GetError());
    return false;
  }
  print_err("OpenGLFramebuffer: context ok");

#if defined(_WIN32) && !PINGUS_GL_ES
  opengl_load_procs();
#endif

  print_err("OpenGLFramebuffer: buffers/programs init...");
#if !PINGUS_GL_ES
  glGenVertexArrays(1, &m_vao);
#endif
  glGenBuffers(1, &m_vbo);

  try
  {
    m_programs.init();
  }
  catch (std::runtime_error const& err)
  {
    log_error("Cannot initialize GL programs: {}", err.what());
    return false;
  }
  print_err("OpenGLFramebuffer: programs ready");

  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

  glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);

  print_err("OpenGLFramebuffer: ready ES={} vendor='{}' renderer='{}' version='{}'",
            PINGUS_GL_ES, reinterpret_cast<char const*>(glGetString(GL_VENDOR)),
            reinterpret_cast<char const*>(glGetString(GL_RENDERER)),
            reinterpret_cast<char const*>(glGetString(GL_VERSION)));
  return true;
}

void
OpenGLFramebuffer::resize(geom::isize const& size)
{
  set_ortho(size.width(), size.height());
}

void
OpenGLFramebuffer::flip()
{
  SDL_GL_SwapWindow(m_window);
}

void
OpenGLFramebuffer::push_cliprect_pixels(geom::irect const& rect)
{
  if (cliprect_stack.empty())
    glEnable(GL_SCISSOR_TEST);

  if (cliprect_stack.empty())
  {
    cliprect_stack.push_back(rect);
  }
  else
  {
    cliprect_stack.push_back(geom::irect(std::max(cliprect_stack.back().left(),   rect.left()),
                                  std::max(cliprect_stack.back().top(),    rect.top()),
                                  std::min(cliprect_stack.back().right(),  rect.right()),
                                  std::min(cliprect_stack.back().bottom(), rect.bottom())));
  }

  glScissor(cliprect_stack.back().left(),
            get_size().height() - cliprect_stack.back().bottom(),
            cliprect_stack.back().width(),
            cliprect_stack.back().height());
}

void
OpenGLFramebuffer::pop_cliprect()
{
  cliprect_stack.pop_back();
  if (cliprect_stack.empty())
  {
    glDisable(GL_SCISSOR_TEST);
  }
  else
  {
    geom::irect const& rect = cliprect_stack.back();
    glScissor(rect.left(),
              get_size().height() - rect.bottom(),
              rect.width(),
              rect.height());
  }
}

void
OpenGLFramebuffer::draw_surface_blits(FramebufferSurface const& src,
                                      SurfaceBlit const* blits, std::size_t count)
{
  if (!blits || count == 0)
    return;

  OpenGLFramebufferSurfaceImpl const* texture =
    static_cast<OpenGLFramebufferSurfaceImpl*>(src.get_impl());
  float tw = static_cast<float>(texture->get_texture_size().width());
  float th = static_cast<float>(texture->get_texture_size().height());

  // Two triangles per blit (x,y,u,v interleaved) — one GL draw for the whole batch.
  std::vector<float> verts;
  verts.reserve(count * 6 * 4);

  auto push_vert = [&](float x, float y, float u, float v) {
    verts.push_back(x);
    verts.push_back(y);
    verts.push_back(u);
    verts.push_back(v);
  };

  for (std::size_t i = 0; i < count; ++i)
  {
    geom::irect const& srcrect = blits[i].srcrect;
    geom::irect const& dstrect = blits[i].dstrect;
    float u0 = static_cast<float>(srcrect.left()) / tw;
    float v0 = static_cast<float>(srcrect.top()) / th;
    float u1 = static_cast<float>(srcrect.right()) / tw;
    float v1 = static_cast<float>(srcrect.bottom()) / th;
    float x0 = static_cast<float>(dstrect.left());
    float y0 = static_cast<float>(dstrect.top());
    float x1 = static_cast<float>(dstrect.right());
    float y1 = static_cast<float>(dstrect.bottom());

    // tri 1: (0,0)-(1,0)-(1,1)  tri 2: (0,0)-(1,1)-(0,1)
    push_vert(x0, y0, u0, v0);
    push_vert(x1, y0, u1, v0);
    push_vert(x1, y1, u1, v1);
    push_vert(x0, y0, u0, v0);
    push_vert(x1, y1, u1, v1);
    push_vert(x0, y1, u0, v1);
  }

  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, texture->get_handle());
  draw_arrays(GL_TRIANGLES, verts.data(), static_cast<int>(count * 6), true);
  glBindTexture(GL_TEXTURE_2D, 0);
}

void
OpenGLFramebuffer::draw_line_pixels(geom::ipoint const& pos1, geom::ipoint const& pos2, Color const& color)
{
  float verts[] = {
    static_cast<float>(pos1.x()), static_cast<float>(pos1.y()),
    static_cast<float>(pos2.x()), static_cast<float>(pos2.y()),
  };
  m_programs.solid.use();
  glUniformMatrix4fv(m_programs.solid_u_mvp, 1, GL_FALSE, m_mvp);
  float c[4] = {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
  glUniform4fv(m_programs.solid_u_color, 1, c);

#if !PINGUS_GL_ES
  glBindVertexArray(m_vao);
#endif
  glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
  glEnableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  glVertexAttribPointer(static_cast<GLuint>(m_programs.solid_a_pos), 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_LINES, 0, 2);
  glDisableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
#if !PINGUS_GL_ES
  glBindVertexArray(0);
#endif
  glUseProgram(0);
}

void
OpenGLFramebuffer::draw_rect_pixels(geom::irect const& rect, Color const& color)
{
  float verts[] = {
    static_cast<float>(rect.left()),  static_cast<float>(rect.top()),
    static_cast<float>(rect.right()), static_cast<float>(rect.top()),
    static_cast<float>(rect.right()), static_cast<float>(rect.bottom()),
    static_cast<float>(rect.left()),  static_cast<float>(rect.bottom()),
  };
  m_programs.solid.use();
  glUniformMatrix4fv(m_programs.solid_u_mvp, 1, GL_FALSE, m_mvp);
  float c[4] = {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
  glUniform4fv(m_programs.solid_u_color, 1, c);

#if !PINGUS_GL_ES
  glBindVertexArray(m_vao);
#endif
  glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
  glEnableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  glVertexAttribPointer(static_cast<GLuint>(m_programs.solid_a_pos), 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_LINE_LOOP, 0, 4);
  glDisableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
#if !PINGUS_GL_ES
  glBindVertexArray(0);
#endif
  glUseProgram(0);
}

void
OpenGLFramebuffer::fill_rect_pixels(geom::irect const& rect, Color const& color)
{
  float x0 = static_cast<float>(rect.left());
  float y0 = static_cast<float>(rect.top());
  float x1 = static_cast<float>(rect.right());
  float y1 = static_cast<float>(rect.bottom());
  float verts[] = { x0, y0, x1, y0, x1, y1, x0, y1 };

  m_programs.solid.use();
  glUniformMatrix4fv(m_programs.solid_u_mvp, 1, GL_FALSE, m_mvp);
  float c[4] = {color.r / 255.f, color.g / 255.f, color.b / 255.f, color.a / 255.f};
  glUniform4fv(m_programs.solid_u_color, 1, c);

#if !PINGUS_GL_ES
  glBindVertexArray(m_vao);
#endif
  glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STREAM_DRAW);
  glEnableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  glVertexAttribPointer(static_cast<GLuint>(m_programs.solid_a_pos), 2, GL_FLOAT, GL_FALSE, 0, nullptr);
  glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
  glDisableVertexAttribArray(static_cast<GLuint>(m_programs.solid_a_pos));
  glBindBuffer(GL_ARRAY_BUFFER, 0);
#if !PINGUS_GL_ES
  glBindVertexArray(0);
#endif
  glUseProgram(0);
}

geom::isize
OpenGLFramebuffer::get_size() const
{
  return {m_width, m_height};
}

} // namespace pingus

/* EOF */
