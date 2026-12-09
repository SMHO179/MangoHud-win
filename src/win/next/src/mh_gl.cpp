#include "mh_gl.h"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "mh_font.h"
#include "mh_gpu_metrics.h"
#include "mh_hook.h"
#include "mh_runtime.h"

namespace {

using mh::Config;
using mh::FontAtlas;
using mh::FontGlyph;
using mh::FrameStats;
using mh::GpuStats;
using mh::gpuStats;
using mh::Runtime;
using mh::SystemStats;

// Minimal GL 3.3 core constants and entry points; no GL SDK dependency.
constexpr unsigned int GL_BLEND = 0x0BE2;
constexpr unsigned int GL_DEPTH_TEST = 0x0B71;
constexpr unsigned int GL_TEXTURE_2D = 0x0DE1;
constexpr unsigned int GL_TEXTURE_MIN_FILTER = 0x2801;
constexpr unsigned int GL_TEXTURE_MAG_FILTER = 0x2800;
constexpr unsigned int GL_TEXTURE_WRAP_S = 0x2802;
constexpr unsigned int GL_TEXTURE_WRAP_T = 0x2803;
constexpr unsigned int GL_LINEAR = 0x2601;
constexpr unsigned int GL_CLAMP_TO_EDGE = 0x812F;
constexpr unsigned int GL_RGBA = 0x1908;
constexpr unsigned int GL_UNSIGNED_BYTE = 0x1401;
constexpr unsigned int GL_SRC_ALPHA = 0x0302;
constexpr unsigned int GL_ONE_MINUS_SRC_ALPHA = 0x0303;
constexpr unsigned int GL_ARRAY_BUFFER = 0x8892;
constexpr unsigned int GL_STATIC_DRAW = 0x88E4;
constexpr unsigned int GL_DYNAMIC_DRAW = 0x88E8;
constexpr unsigned int GL_VERTEX_SHADER = 0x8B31;
constexpr unsigned int GL_FRAGMENT_SHADER = 0x8B30;
constexpr unsigned int GL_COMPILE_STATUS = 0x8B81;
constexpr unsigned int GL_LINK_STATUS = 0x8B82;
constexpr unsigned int GL_CURRENT_PROGRAM = 0x8B8D;
constexpr unsigned int GL_VERTEX_ARRAY_BINDING = 0x85B5;
constexpr unsigned int GL_TEXTURE_BINDING_2D = 0x8069;
constexpr unsigned int GL_VIEWPORT = 0x0BA2;
constexpr unsigned int GL_BLEND_SRC_RGB = 0x80C9;
constexpr unsigned int GL_BLEND_DST_RGB = 0x80C8;
constexpr unsigned int GL_FLOAT = 0x1406;
constexpr unsigned int GL_TRIANGLES = 0x0004;
constexpr unsigned int GL_FALSE = 0;
constexpr unsigned int GL_TRUE = 1;

using GLenum = unsigned int;
using GLuint = unsigned int;
using GLint = int;
using GLsizei = int;
using GLboolean = unsigned char;
using GLintptr = std::intptr_t;
using GLsizeiptr = std::intptr_t;

using GlCreateShaderFn = GLuint(APIENTRY*)(GLenum);
using GlShaderSourceFn = void(APIENTRY*)(GLuint, GLsizei, const char**, const GLint*);
using GlCompileShaderFn = void(APIENTRY*)(GLuint);
using GlGetShaderivFn = void(APIENTRY*)(GLuint, GLenum, GLint*);
using GlDeleteShaderFn = void(APIENTRY*)(GLuint);
using GlCreateProgramFn = GLuint(APIENTRY*)();
using GlAttachShaderFn = void(APIENTRY*)(GLuint, GLuint);
using GlLinkProgramFn = void(APIENTRY*)(GLuint);
using GlGetProgramivFn = void(APIENTRY*)(GLuint, GLenum, GLint*);
using GlUseProgramFn = void(APIENTRY*)(GLuint);
using GlGetUniformLocationFn = GLint(APIENTRY*)(GLuint, const char*);
using GlUniform1iFn = void(APIENTRY*)(GLint, GLint);
using GlGenBuffersFn = void(APIENTRY*)(GLsizei, GLuint*);
using GlBindBufferFn = void(APIENTRY*)(GLenum, GLuint);
using GlBufferDataFn = void(APIENTRY*)(GLenum, GLsizeiptr, const void*, GLenum);
using GlBufferSubDataFn = void(APIENTRY*)(GLenum, GLintptr, GLsizeiptr, const void*);
using GlGenVertexArraysFn = void(APIENTRY*)(GLsizei, GLuint*);
using GlBindVertexArrayFn = void(APIENTRY*)(GLuint);
using GlVertexAttribPointerFn =
    void(APIENTRY*)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
using GlEnableVertexAttribArrayFn = void(APIENTRY*)(GLuint);
using GlGenTexturesFn = void(APIENTRY*)(GLsizei, GLuint*);
using GlBindTextureFn = void(APIENTRY*)(GLenum, GLuint);
using GlTexImage2DFn = void(APIENTRY*)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum,
                                       GLenum, const void*);
using GlTexParameteriFn = void(APIENTRY*)(GLenum, GLenum, GLint);
using GlEnableFn = void(APIENTRY*)(GLenum);
using GlDisableFn = void(APIENTRY*)(GLenum);
using GlBlendFuncFn = void(APIENTRY*)(GLenum, GLenum);
using GlViewportFn = void(APIENTRY*)(GLint, GLint, GLsizei, GLsizei);
using GlDrawArraysFn = void(APIENTRY*)(GLenum, GLint, GLsizei);
using GlGetIntegervFn = void(APIENTRY*)(GLenum, GLint*);
using GlIsEnabledFn = GLboolean(APIENTRY*)(GLenum);

struct Vertex {
    float x, y;
    float r, g, b, a;
    float u, v;
};

constexpr int kMaxVertices = 6 * 1024;

struct Gl {
    GlCreateShaderFn create_shader = nullptr;
    GlShaderSourceFn shader_source = nullptr;
    GlCompileShaderFn compile_shader = nullptr;
    GlGetShaderivFn get_shaderiv = nullptr;
    GlDeleteShaderFn delete_shader = nullptr;
    GlCreateProgramFn create_program = nullptr;
    GlAttachShaderFn attach_shader = nullptr;
    GlLinkProgramFn link_program = nullptr;
    GlGetProgramivFn get_programiv = nullptr;
    GlUseProgramFn use_program = nullptr;
    GlGetUniformLocationFn get_uniform_location = nullptr;
    GlUniform1iFn uniform1i = nullptr;
    GlGenBuffersFn gen_buffers = nullptr;
    GlBindBufferFn bind_buffer = nullptr;
    GlBufferDataFn buffer_data = nullptr;
    GlBufferSubDataFn buffer_sub_data = nullptr;
    GlGenVertexArraysFn gen_vertex_arrays = nullptr;
    GlBindVertexArrayFn bind_vertex_array = nullptr;
    GlVertexAttribPointerFn vertex_attrib_pointer = nullptr;
    GlEnableVertexAttribArrayFn enable_vertex_attrib_array = nullptr;
    GlGenTexturesFn gen_textures = nullptr;
    GlBindTextureFn bind_texture = nullptr;
    GlTexImage2DFn tex_image2d = nullptr;
    GlTexParameteriFn tex_parameteri = nullptr;
    GlEnableFn enable = nullptr;
    GlDisableFn disable = nullptr;
    GlBlendFuncFn blend_func = nullptr;
    GlViewportFn viewport = nullptr;
    GlDrawArraysFn draw_arrays = nullptr;
    GlGetIntegervFn get_integerv = nullptr;
    GlIsEnabledFn is_enabled = nullptr;
    bool ready = false;
    bool unavailable = false;
    GLuint program = 0;
    GLuint vertex_array = 0;
    GLuint vertex_buffer = 0;
    GLuint texture = 0;
    GLint atlas_uniform = -1;
};

Gl gl;

const char* vertex_source =
    "#version 330 core\n"
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec4 aColor;\n"
    "layout(location = 2) in vec2 aUV;\n"
    "out vec4 vColor;\n"
    "out vec2 vUV;\n"
    "void main() { gl_Position = vec4(aPos, 0.0, 1.0); vColor = aColor; vUV = aUV; }\n";

const char* fragment_source =
    "#version 330 core\n"
    "in vec4 vColor;\n"
    "in vec2 vUV;\n"
    "uniform sampler2D uAtlas;\n"
    "out vec4 outputColor;\n"
    "void main() { outputColor = vColor * texture(uAtlas, vUV); }\n";

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif
template <class T>
T getProc(const char* name) noexcept {
    void* address = reinterpret_cast<void*>(wglGetProcAddress(name));
    // OpenGL 1.1 entry points live in opengl32.dll itself, not in
    // wglGetProcAddress. Some drivers also return 1/2/3 for missing entries.
    if (!address || address == reinterpret_cast<void*>(1) ||
        address == reinterpret_cast<void*>(2) || address == reinterpret_cast<void*>(3)) {
        HMODULE module = GetModuleHandleA("opengl32.dll");
        address = module ? reinterpret_cast<void*>(GetProcAddress(module, name)) : nullptr;
    }
    return reinterpret_cast<T>(address);
}
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

bool loadFunctions() noexcept {
    if (gl.ready || gl.unavailable)
        return gl.ready;
    gl.create_shader = getProc<GlCreateShaderFn>("glCreateShader");
    gl.shader_source = getProc<GlShaderSourceFn>("glShaderSource");
    gl.compile_shader = getProc<GlCompileShaderFn>("glCompileShader");
    gl.get_shaderiv = getProc<GlGetShaderivFn>("glGetShaderiv");
    gl.delete_shader = getProc<GlDeleteShaderFn>("glDeleteShader");
    gl.create_program = getProc<GlCreateProgramFn>("glCreateProgram");
    gl.attach_shader = getProc<GlAttachShaderFn>("glAttachShader");
    gl.link_program = getProc<GlLinkProgramFn>("glLinkProgram");
    gl.get_programiv = getProc<GlGetProgramivFn>("glGetProgramiv");
    gl.use_program = getProc<GlUseProgramFn>("glUseProgram");
    gl.get_uniform_location = getProc<GlGetUniformLocationFn>("glGetUniformLocation");
    gl.uniform1i = getProc<GlUniform1iFn>("glUniform1i");
    gl.gen_buffers = getProc<GlGenBuffersFn>("glGenBuffers");
    gl.bind_buffer = getProc<GlBindBufferFn>("glBindBuffer");
    gl.buffer_data = getProc<GlBufferDataFn>("glBufferData");
    gl.buffer_sub_data = getProc<GlBufferSubDataFn>("glBufferSubData");
    gl.gen_vertex_arrays = getProc<GlGenVertexArraysFn>("glGenVertexArrays");
    gl.bind_vertex_array = getProc<GlBindVertexArrayFn>("glBindVertexArray");
    gl.vertex_attrib_pointer = getProc<GlVertexAttribPointerFn>("glVertexAttribPointer");
    gl.enable_vertex_attrib_array = getProc<GlEnableVertexAttribArrayFn>("glEnableVertexAttribArray");
    gl.gen_textures = getProc<GlGenTexturesFn>("glGenTextures");
    gl.bind_texture = getProc<GlBindTextureFn>("glBindTexture");
    gl.tex_image2d = getProc<GlTexImage2DFn>("glTexImage2D");
    gl.tex_parameteri = getProc<GlTexParameteriFn>("glTexParameteri");
    gl.enable = getProc<GlEnableFn>("glEnable");
    gl.disable = getProc<GlDisableFn>("glDisable");
    gl.blend_func = getProc<GlBlendFuncFn>("glBlendFunc");
    gl.viewport = getProc<GlViewportFn>("glViewport");
    gl.draw_arrays = getProc<GlDrawArraysFn>("glDrawArrays");
    gl.get_integerv = getProc<GlGetIntegervFn>("glGetIntegerv");
    gl.is_enabled = getProc<GlIsEnabledFn>("glIsEnabled");

    if (!gl.create_shader || !gl.shader_source || !gl.compile_shader || !gl.get_shaderiv ||
        !gl.create_program || !gl.attach_shader || !gl.link_program || !gl.get_programiv ||
        !gl.use_program || !gl.get_uniform_location || !gl.uniform1i || !gl.gen_buffers ||
        !gl.bind_buffer || !gl.buffer_data || !gl.buffer_sub_data || !gl.gen_vertex_arrays ||
        !gl.bind_vertex_array || !gl.vertex_attrib_pointer || !gl.enable_vertex_attrib_array ||
        !gl.gen_textures || !gl.bind_texture || !gl.tex_image2d || !gl.tex_parameteri ||
        !gl.enable || !gl.disable || !gl.blend_func || !gl.viewport || !gl.draw_arrays ||
        !gl.get_integerv || !gl.is_enabled) {
        gl.unavailable = true;
        return false;
    }

    GLuint vs = gl.create_shader(GL_VERTEX_SHADER);
    gl.shader_source(vs, 1, &vertex_source, nullptr);
    gl.compile_shader(vs);
    GLint vertex_compiled = 0;
    gl.get_shaderiv(vs, GL_COMPILE_STATUS, &vertex_compiled);
    GLuint fs = gl.create_shader(GL_FRAGMENT_SHADER);
    gl.shader_source(fs, 1, &fragment_source, nullptr);
    gl.compile_shader(fs);
    GLint fragment_compiled = 0;
    gl.get_shaderiv(fs, GL_COMPILE_STATUS, &fragment_compiled);
    if (!vertex_compiled || !fragment_compiled) {
        gl.delete_shader(vs);
        gl.delete_shader(fs);
        gl.unavailable = true;
        return false;
    }

    gl.program = gl.create_program();
    gl.attach_shader(gl.program, vs);
    gl.attach_shader(gl.program, fs);
    gl.link_program(gl.program);
    GLint linked = 0;
    gl.get_programiv(gl.program, GL_LINK_STATUS, &linked);
    gl.delete_shader(vs);
    gl.delete_shader(fs);
    if (!linked) {
        gl.unavailable = true;
        return false;
    }
    gl.atlas_uniform = gl.get_uniform_location(gl.program, "uAtlas");

    const mh::FontAtlas& font = mh::fontAtlas();
    gl.gen_vertex_arrays(1, &gl.vertex_array);
    gl.bind_vertex_array(gl.vertex_array);
    gl.gen_buffers(1, &gl.vertex_buffer);
    gl.bind_buffer(GL_ARRAY_BUFFER, gl.vertex_buffer);
    gl.buffer_data(GL_ARRAY_BUFFER, sizeof(Vertex) * kMaxVertices, nullptr, GL_DYNAMIC_DRAW);
    gl.vertex_attrib_pointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                             reinterpret_cast<const void*>(0));
    gl.vertex_attrib_pointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                             reinterpret_cast<const void*>(8));
    gl.vertex_attrib_pointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                             reinterpret_cast<const void*>(24));
    gl.enable_vertex_attrib_array(0);
    gl.enable_vertex_attrib_array(1);
    gl.enable_vertex_attrib_array(2);

    gl.gen_textures(1, &gl.texture);
    gl.bind_texture(GL_TEXTURE_2D, gl.texture);
    gl.tex_image2d(GL_TEXTURE_2D, 0, GL_RGBA, mh::FontAtlas::kSize, mh::FontAtlas::kSize, 0,
                   GL_RGBA, GL_UNSIGNED_BYTE, font.pixels);
    gl.tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    gl.tex_parameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    gl.use_program(gl.program);
    gl.uniform1i(gl.atlas_uniform, 0);
    gl.use_program(0);
    gl.bind_vertex_array(0);
    gl.bind_texture(GL_TEXTURE_2D, 0);
    gl.ready = true;
    return true;
}

void emitQuad(Vertex* vertices, int& count, float x, float y, float width, float height,
              float u0, float v0, float u1, float v1, float r, float g, float b, float a,
              float screen_width, float screen_height) noexcept {
    if (count + 6 > kMaxVertices)
        return;
    const float left = 2.0f * x / screen_width - 1.0f;
    const float top = 1.0f - 2.0f * y / screen_height;
    const float right = 2.0f * (x + width) / screen_width - 1.0f;
    const float bottom = 1.0f - 2.0f * (y + height) / screen_height;
    vertices[count++] = Vertex{left, top, r, g, b, a, u0, v0};
    vertices[count++] = Vertex{right, top, r, g, b, a, u1, v0};
    vertices[count++] = Vertex{left, bottom, r, g, b, a, u0, v1};
    vertices[count++] = Vertex{left, bottom, r, g, b, a, u0, v1};
    vertices[count++] = Vertex{right, top, r, g, b, a, u1, v0};
    vertices[count++] = Vertex{right, bottom, r, g, b, a, u1, v1};
}

unsigned draw_count = 0;

void draw() noexcept {
    if (!wglGetCurrentContext() || !loadFunctions() || !Runtime::instance().enabled())
        return;
    if (!Runtime::instance().config().fps && !Runtime::instance().config().frametime &&
        !Runtime::instance().config().cpu && !Runtime::instance().config().ram)
        return;

    GLint old_viewport[4]{};
    gl.get_integerv(GL_VIEWPORT, old_viewport);
    if (old_viewport[2] <= 0 || old_viewport[3] <= 0)
        return;

    const Config& config = Runtime::instance().config();
    const FrameStats& frame = Runtime::instance().frameStats();
    const SystemStats& system = Runtime::instance().systemStats();
    const FontAtlas& font = mh::fontAtlas();

    char lines[5][96];
    int line_count = 0;
    if (config.fps)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "FPS %.1f", frame.fps);
    if (config.frametime)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "Frame %.2f ms  p95 %.2f",
                      frame.avg_ms, frame.p95_ms);
    if (config.cpu)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "CPU %.1f%%", system.cpu_percent);
    if (config.ram)
        std::snprintf(lines[line_count++], sizeof(lines[0]), "RAM %.1f / %.1f GB",
                      system.ram_used / 1073741824.0, system.ram_total / 1073741824.0);
    if (config.gpu) {
        const GpuStats& gpu = gpuStats();
        if (gpu.available)
            std::snprintf(lines[line_count++], sizeof(lines[0]), "GPU %.1f%%", gpu.usage_percent);
        else
            std::snprintf(lines[line_count++], sizeof(lines[0]), "GPU N/A");
    }

    Vertex vertices[kMaxVertices];
    int count = 0;
    const float screen_width = static_cast<float>(old_viewport[2]);
    const float screen_height = static_cast<float>(old_viewport[3]);
    const float white_u = static_cast<float>(FontAtlas::kSize - 1) / FontAtlas::kSize;

    float y = 10.0f;
    for (int line = 0; line < line_count; ++line) {
        const char* text = lines[line];
        float width = 0.0f;
        for (const char* p = text; *p; ++p) {
            const int index = static_cast<unsigned char>(*p) - FontAtlas::kFirstChar;
            if (index >= 0 && index < FontAtlas::kGlyphCount)
                width += font.glyphs[index].advance;
        }
        emitQuad(vertices, count, 6.0f, y, width + 10.0f, font.line_height + 2.0f,
                 white_u, white_u, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.62f,
                 screen_width, screen_height);

        float x = 10.0f;
        for (const char* p = text; *p; ++p) {
            const int index = static_cast<unsigned char>(*p) - FontAtlas::kFirstChar;
            if (index < 0 || index >= FontAtlas::kGlyphCount)
                continue;
            const FontGlyph& glyph = font.glyphs[index];
            if (glyph.width > 0.0f && glyph.height > 0.0f) {
                emitQuad(vertices, count, x + glyph.offset_x, y + glyph.offset_y,
                         glyph.width, glyph.height, glyph.u0, glyph.v0, glyph.u1, glyph.v1,
                         1.0f, 1.0f, 1.0f, 1.0f, screen_width, screen_height);
            }
            x += glyph.advance;
        }
        y += font.line_height;
    }

    GLint old_program = 0;
    GLint old_vao = 0;
    GLint old_texture = 0;
    GLint old_src = GL_SRC_ALPHA;
    GLint old_dst = GL_ONE_MINUS_SRC_ALPHA;
    GLboolean old_blend = GL_FALSE;
    gl.get_integerv(GL_CURRENT_PROGRAM, &old_program);
    gl.get_integerv(GL_VERTEX_ARRAY_BINDING, &old_vao);
    gl.get_integerv(GL_TEXTURE_BINDING_2D, &old_texture);
    gl.get_integerv(GL_BLEND_SRC_RGB, &old_src);
    gl.get_integerv(GL_BLEND_DST_RGB, &old_dst);
    old_blend = gl.is_enabled(GL_BLEND);
    const GLboolean old_depth = gl.is_enabled(GL_DEPTH_TEST);
    gl.enable(GL_BLEND);
    gl.blend_func(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    gl.disable(GL_DEPTH_TEST);
    gl.viewport(0, 0, static_cast<GLsizei>(screen_width), static_cast<GLsizei>(screen_height));

    gl.bind_vertex_array(gl.vertex_array);
    gl.bind_buffer(GL_ARRAY_BUFFER, gl.vertex_buffer);
    gl.buffer_sub_data(GL_ARRAY_BUFFER, 0, static_cast<GLsizeiptr>(count) * sizeof(Vertex),
                       vertices);
    gl.bind_texture(GL_TEXTURE_2D, gl.texture);
    gl.use_program(gl.program);
    gl.uniform1i(gl.atlas_uniform, 0);
    gl.draw_arrays(GL_TRIANGLES, 0, count);
    ++draw_count;

    gl.use_program(static_cast<GLuint>(old_program));
    gl.bind_vertex_array(static_cast<GLuint>(old_vao));
    gl.bind_texture(GL_TEXTURE_2D, static_cast<GLuint>(old_texture));
    gl.blend_func(static_cast<GLenum>(old_src), static_cast<GLenum>(old_dst));
    if (!old_blend)
        gl.disable(GL_BLEND);
    if (old_depth)
        gl.enable(GL_DEPTH_TEST);
    gl.viewport(old_viewport[0], old_viewport[1], old_viewport[2], old_viewport[3]);
}

mh::IATHook swap_buffers_hook;
void* original_swap_buffers = nullptr;

BOOL WINAPI hkSwapBuffers(HDC dc) noexcept {
    Runtime::instance().onPresent();
    draw();
    const auto original = reinterpret_cast<BOOL(WINAPI*)(HDC)>(original_swap_buffers);
    return original ? original(dc) : FALSE;
}

} // namespace

namespace mh::gl {

bool install() noexcept {
    return swap_buffers_hook.installGlobal("gdi32.dll", "SwapBuffers",
                                           reinterpret_cast<void*>(&hkSwapBuffers),
                                           &original_swap_buffers);
}

void shutdown() noexcept {
    swap_buffers_hook.uninstall();
    original_swap_buffers = nullptr;
}

unsigned drawCount() noexcept {
    return draw_count;
}

} // namespace mh::gl
