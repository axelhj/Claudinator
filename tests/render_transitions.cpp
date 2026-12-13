// End-to-end GPU regression: depth-resolved LODs must blend without background
// leakage.
#include "gl.hpp"
#include "shader_src.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <vector>
#ifdef _WIN32
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif
int main(int, char **) {
  if (!SDL_Init(SDL_INIT_VIDEO))
    return 2;
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 6);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_Window *window = SDL_CreateWindow("Transition regression", 32, 32,
                                        SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  if (!window)
    return 2;
  SDL_GLContext context = SDL_GL_CreateContext(window);
  if (!context || !gladLoadGL(SDL_GL_GetProcAddress))
    return 2;
  auto load = [&](const std::string &name) -> std::optional<std::string> {
    std::ifstream file(name.starts_with("pixel_")
                           ? std::string(TOWN_TEST_SHADER_DIR) + "/" + name
                           : std::string(TOWN_SHADER_DIR) + "/" + name);
    if (!file)
      return {};
    std::ostringstream s;
    s << file.rdbuf();
    return s.str();
  };
  auto compile = [&](const char *vert, const char *frag) {
    GLuint program = glCreateProgram();
    for (auto [name, type] : {std::pair{vert, GL_VERTEX_SHADER},
                              std::pair{frag, GL_FRAGMENT_SHADER}}) {
      std::string error;
      auto source = expandIncludes(name, load, error);
      if (!source) {
        std::puts(error.c_str());
        std::exit(2);
      }
      GLuint shader = glCreateShader(type);
      const char *text = source->text.c_str();
      glShaderSource(shader, 1, &text, nullptr);
      glCompileShader(shader);
      GLint ok = 0;
      glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
      if (!ok) {
        char log[4096];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::puts(log);
        std::exit(3);
      }
      glAttachShader(program, shader);
    }
    glLinkProgram(program);
    GLint ok = 0;
    glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok)
      std::exit(4);
    return program;
  };
  GLuint surface = compile("pixel_transition.vert", "pixel_transition.frag"),
         composite = compile("fullscreen.vert", "alpha_composite.frag");
  auto texture = [&](GLenum format, bool msaa) {
    GLuint id;
    glCreateTextures(msaa ? GL_TEXTURE_2D_MULTISAMPLE : GL_TEXTURE_2D, 1, &id);
    if (msaa)
      glTextureStorage2DMultisample(id, 4, format, 2, 2, GL_TRUE);
    else
      glTextureStorage2D(id, 1, format, 2, 2);
    return id;
  };
  std::array<GLuint, 3> color, id, depth, fbo;
  for (int i = 0; i < 3; ++i) {
    color[i] = texture(GL_RGBA32F, true);
    id[i] = texture(GL_R32UI, true);
    depth[i] = texture(GL_DEPTH_COMPONENT32F, true);
    glCreateFramebuffers(1, &fbo[i]);
    glNamedFramebufferTexture(fbo[i], GL_COLOR_ATTACHMENT0, color[i], 0);
    glNamedFramebufferTexture(fbo[i], GL_COLOR_ATTACHMENT1, id[i], 0);
    glNamedFramebufferTexture(fbo[i], GL_DEPTH_ATTACHMENT, depth[i], 0);
    GLenum buffers[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glNamedFramebufferDrawBuffers(fbo[i], 2, buffers);
  }
  GLuint base, final, baseColor = texture(GL_RGBA32F, true),
                      baseDepth = texture(GL_DEPTH_COMPONENT32F, true),
                      finalColor = texture(GL_RGBA32F, false);
  glCreateFramebuffers(1, &base);
  glNamedFramebufferTexture(base, GL_COLOR_ATTACHMENT0, baseColor, 0);
  glNamedFramebufferTexture(base, GL_DEPTH_ATTACHMENT, baseDepth, 0);
  glCreateFramebuffers(1, &final);
  glNamedFramebufferTexture(final, GL_COLOR_ATTACHMENT0, finalColor, 0);
  GLuint vao;
  glCreateVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glViewport(0, 0, 2, 2);
  glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
  GLuint coverage;
  glCreateTextures(GL_TEXTURE_2D_ARRAY, 1, &coverage);
  glTextureStorage3D(coverage, 1, GL_R8UI, 1, 1, 4);
  glTextureParameteri(coverage, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTextureParameteri(coverage, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glBindTextureUnit(14, coverage);
  struct Layer {
    std::array<float, 3> rgb;
    float opacity, z;
    GLuint identity;
    int phase;
    int farLevel = -1;
  };
  auto draw = [&](const Layer &layer) {
    glUniform3fv(glGetUniformLocation(surface, "uTestColor"), 1,
                 layer.rgb.data());
    glUniform1f(glGetUniformLocation(surface, "uTestOpacity"), layer.opacity);
    glUniform1f(glGetUniformLocation(surface, "uTestDepth"), layer.z);
    glUniform1ui(glGetUniformLocation(surface, "uTestId"), layer.identity);
    glUniform1i(glGetUniformLocation(surface, "uTestPhase"), layer.phase);
    glUniform1i(glGetUniformLocation(surface, "uTestFar"), layer.farLevel >= 0);
    glUniform1i(glGetUniformLocation(surface, "uFarTileLevel"), layer.farLevel);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  };
  auto resolve = [&](const std::vector<Layer> &layers) {
    const float green[] = {0, 1, 0, 1}, zero[] = {0, 0, 0, 0};
    const GLuint empty[] = {0, 0, 0, 0};
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_GEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, base);
    glClearNamedFramebufferfv(base, GL_COLOR, 0, green);
    glClearNamedFramebufferfv(base, GL_DEPTH, 0, zero);
    glUseProgram(surface);
    glUniform1i(glGetUniformLocation(surface, "uAlphaPass"), 0);
    for (const auto &l : layers)
      draw(l);
    glUniform1i(glGetUniformLocation(surface, "uAlphaPass"), 1);
    for (int p = 0; p < 3; ++p) {
      glBindFramebuffer(GL_FRAMEBUFFER, fbo[p]);
      glClearNamedFramebufferfv(fbo[p], GL_COLOR, 0, zero);
      glClearNamedFramebufferuiv(fbo[p], GL_COLOR, 1, empty);
      glCopyImageSubData(baseDepth, GL_TEXTURE_2D_MULTISAMPLE, 0, 0, 0, 0,
                         depth[p], GL_TEXTURE_2D_MULTISAMPLE, 0, 0, 0, 0, 2, 2,
                         1);
      glUniform1i(glGetUniformLocation(surface, "uAlphaPhase"), p);
      for (const auto &l : layers)
        draw(l);
    }
    glBlitNamedFramebuffer(base, final, 0, 0, 2, 2, 0, 0, 2, 2,
                           GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, final);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendEquation(GL_FUNC_ADD);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(composite);
    for (int i = 0; i < 3; ++i) {
      glBindTextureUnit(i, color[i]);
      glBindTextureUnit(i + 3, id[i]);
      glBindTextureUnit(i + 6, depth[i]);
    }
    glDrawArrays(GL_TRIANGLES, 0, 3);
    std::array<float, 16> pixels;
    glGetTextureImage(finalColor, 0, GL_RGBA, GL_FLOAT, sizeof(pixels),
                      pixels.data());
    return std::array<float, 3>{pixels[0], pixels[1], pixels[2]};
  };
  bool passed = true;
  auto check = [&](const char *name, std::vector<Layer> layers,
                   std::array<float, 3> expected) {
    auto actual = resolve(layers);
    std::printf("%s: %.3f %.3f %.3f%c", name, actual[0], actual[1], actual[2],
                10);
    for (int i = 0; i < 3; ++i)
      passed &= std::abs(actual[i] - expected[i]) < .002f;
  };
  for (float t : {0.f, .25f, .5f, .75f, 1.f})
    check("complementary",
          {{{1, 0, 0}, t, .6f, 7, 0}, {{0, 0, 1}, 1 - t, .5f, 7, 1}},
          {t, 0, 1 - t});
  check("self occlusion",
        {{{0, 1, 0}, .5f, .2f, 7, 0},
         {{1, 0, 0}, .5f, .6f, 7, 0},
         {{0, 0, 1}, .5f, .5f, 7, 1}},
        {.5f, 0, .5f});
  check("unrelated objects",
        {{{1, 0, 0}, .5f, .6f, 7, 0}, {{0, 0, 1}, .5f, .5f, 9, 1}},
        {.5f, .25f, .25f});
  check("unrelated object between two tree surfaces",
        {{{1, 0, 0}, .5f, .7f, 7, 0},
         {{0, 1, 0}, .5f, .5f, 9, 2},
         {{0, 0, 1}, .5f, .3f, 7, 1}},
        {.5f, .25f, .25f});
  check("three representations",
        {{{1, 0, 0}, .5f, .6f, 7, 0},
         {{0, 0, 1}, .25f, .5f, 7, 1},
         {{0, 1, 0}, .25f, .4f, 7, 2}},
        {.5f, .25f, .25f});
  check("leaf gap", {{{1, 0, 0}, .5f, .6f, 7, 0}, {{0, 0, 1}, 0, .5f, 7, 1}},
        {.5f, .5f, 0});
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  const unsigned char pair[] = {128, 255, 0, 0};
  glTextureSubImage3D(coverage, 0, 0, 0, 0, 1, 1, 4, GL_RED_INTEGER,
                      GL_UNSIGNED_BYTE, pair);
  check("far tile pair",
        {{{1, 0, 0}, 0, .6f, 7, 0, 0}, {{0, 0, 1}, 0, .5f, 7, 0, 1}},
        {128.f / 255, 0, 127.f / 255});
  const unsigned char hierarchy[] = {128, 64, 255, 0};
  glTextureSubImage3D(coverage, 0, 0, 0, 0, 1, 1, 4, GL_RED_INTEGER,
                      GL_UNSIGNED_BYTE, hierarchy);
  check("far tile ancestors",
        {{{1, 0, 0}, 0, .6f, 7, 0, 0},
         {{0, 0, 1}, 0, .5f, 7, 0, 1},
         {{0, 0, 1}, 0, .4f, 7, 0, 2}},
        {128.f / 255, 0, 127.f / 255});
  const int result = passed && glGetError() == GL_NO_ERROR ? 0 : 1;
  SDL_GL_DestroyContext(context);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return result;
}
