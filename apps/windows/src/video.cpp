// Imagem do jogo em OpenGL 3.2 core, com os quatro filtros (nítido, suavizado, scanlines, CRT).
#include "common.hpp"
#include <cstdio>

typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLenum;
typedef float GLfloat;
typedef char GLchar;
typedef unsigned int GLbitfield;
#if defined(_WIN32)
#define GLAPI __stdcall
#else
#define GLAPI
#endif

#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_TEXTURE_2D 0x0DE1
#define GL_RGBA8 0x8058
#define GL_RGBA 0x1908
#define GL_BGRA 0x80E1
#define GL_UNSIGNED_BYTE 0x1401
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_LINEAR 0x2601
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_TRIANGLE_STRIP 0x0005
#define GL_TEXTURE0 0x84C0
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_UNPACK_ROW_LENGTH 0x0CF2

#define GLFUNCS \
    X(GLuint, CreateShader, (GLenum)) \
    X(void, ShaderSource, (GLuint, GLsizei, const GLchar* const*, const GLint*)) \
    X(void, CompileShader, (GLuint)) \
    X(void, GetShaderiv, (GLuint, GLenum, GLint*)) \
    X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei*, GLchar*)) \
    X(GLuint, CreateProgram, ()) \
    X(void, AttachShader, (GLuint, GLuint)) \
    X(void, LinkProgram, (GLuint)) \
    X(void, GetProgramiv, (GLuint, GLenum, GLint*)) \
    X(void, UseProgram, (GLuint)) \
    X(GLint, GetUniformLocation, (GLuint, const GLchar*)) \
    X(void, Uniform1i, (GLint, GLint)) \
    X(void, Uniform2f, (GLint, GLfloat, GLfloat)) \
    X(void, GenVertexArrays, (GLsizei, GLuint*)) \
    X(void, BindVertexArray, (GLuint)) \
    X(void, GenTextures, (GLsizei, GLuint*)) \
    X(void, BindTexture, (GLenum, GLuint)) \
    X(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*)) \
    X(void, TexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void*)) \
    X(void, TexParameteri, (GLenum, GLenum, GLint)) \
    X(void, PixelStorei, (GLenum, GLint)) \
    X(void, ActiveTexture, (GLenum)) \
    X(void, Viewport, (GLint, GLint, GLsizei, GLsizei)) \
    X(void, DrawArrays, (GLenum, GLint, GLsizei)) \
    X(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    X(void, Clear, (GLbitfield)) \
    X(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))

#define X(ret, name, args) typedef ret(GLAPI* PFN_##name) args; static PFN_##name gl##name;
GLFUNCS
#undef X

namespace video {

static const char* VS = R"(#version 150
out vec2 uv;
void main() {
    vec2 p[4] = vec2[4](vec2(-1,-1), vec2(1,-1), vec2(-1,1), vec2(1,1));
    gl_Position = vec4(p[gl_VertexID], 0, 1);
    uv = vec2((p[gl_VertexID].x + 1.0) * 0.5, (1.0 - p[gl_VertexID].y) * 0.5);
})";

static const char* FS = R"(#version 150
in vec2 uv;
out vec4 color;
uniform sampler2D t;
uniform vec2 ts;
uniform vec2 os;
uniform vec2 origin;
uniform int mode;

// "sharp bilinear": pixels do mesmo tamanho mesmo em escala quebrada, sem borrão
vec3 sharp(vec2 uv) {
    vec2 texel = uv * ts;
    vec2 scale = max(os / ts, vec2(1.0));
    vec2 fl = floor(texel);
    vec2 fr = fract(texel) - 0.5;
    vec2 rr = 0.5 - 0.5 / scale;
    vec2 f = (fr - clamp(fr, -rr, rr)) * scale + 0.5;
    return texture(t, (fl + f) / ts).rgb;
}

void main() {
    if (mode == 1) { color = vec4(texture(t, uv).rgb, 1); return; }
    if (mode == 0) { color = vec4(sharp(uv), 1); return; }
    if (mode == 2) {
        vec3 c = sharp(uv);
        float y = fract(uv.y * ts.y);
        float scan = 0.5 + 0.5 * sin(3.14159265 * y);
        color = vec4(min(c * mix(0.45, 1.18, scan), 1.0), 1);
        return;
    }
    // CRT
    vec2 cc = uv * 2.0 - 1.0;
    cc *= 1.0 + vec2(cc.y * cc.y, cc.x * cc.x) * vec2(0.030, 0.042);
    vec2 cuv = cc * 0.5 + 0.5;
    if (any(lessThan(cuv, vec2(0.0))) || any(greaterThan(cuv, vec2(1.0)))) { color = vec4(0, 0, 0, 1); return; }
    vec2 texel = cuv * ts;
    float ty = (floor(texel.y) + 0.5) / ts.y;
    float dx = 0.35 / ts.x;
    vec3 c = texture(t, vec2(cuv.x, ty)).rgb * 0.6
           + texture(t, vec2(cuv.x - dx, ty)).rgb * 0.2
           + texture(t, vec2(cuv.x + dx, ty)).rgb * 0.2;
    c = pow(c, vec3(2.2));
    float y = fract(texel.y) - 0.5;
    float lum = dot(c, vec3(0.3, 0.59, 0.11));
    float w = mix(0.24, 0.40, lum);
    c *= exp(-(y * y) / (2.0 * w * w));
    int mx = int(gl_FragCoord.x - origin.x) % 3;
    vec3 m = vec3(0.82);
    if (mx == 0) m.r = 1.12; else if (mx == 1) m.g = 1.12; else m.b = 1.12;
    c *= m;
    vec2 v = cuv * (1.0 - cuv);
    c *= pow(clamp(v.x * v.y * 16.0, 0.0, 1.0), 0.18) * 1.45;
    vec2 e = smoothstep(vec2(0.0), vec2(0.006), cuv) * smoothstep(vec2(0.0), vec2(0.006), 1.0 - cuv);
    c *= e.x * e.y;
    color = vec4(pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2)), 1);
})";

static GLuint prog = 0, vao = 0, tex = 0;
static GLint u_ts, u_os, u_mode, u_origin, u_t;
static int tw = 0, th = 0;
static uint64_t last_seq = ~0ull;

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, sizeof log, nullptr, log); SDL_Log("shader: %s", log); }
    return s;
}

bool init() {
#define X(ret, name, args) gl##name = (PFN_##name)SDL_GL_GetProcAddress("gl" #name); if (!gl##name) { SDL_Log("sem gl" #name); return false; }
    GLFUNCS
#undef X
    prog = glCreateProgram();
    glAttachShader(prog, compile(GL_VERTEX_SHADER, VS));
    glAttachShader(prog, compile(GL_FRAGMENT_SHADER, FS));
    glLinkProgram(prog);
    GLint ok = 0;
    glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) return false;
    u_ts = glGetUniformLocation(prog, "ts");
    u_os = glGetUniformLocation(prog, "os");
    u_mode = glGetUniformLocation(prog, "mode");
    u_origin = glGetUniformLocation(prog, "origin");
    u_t = glGetUniformLocation(prog, "t");
    glGenVertexArrays(1, &vao);
    glGenTextures(1, &tex);
    return true;
}

unsigned make_texture(const uint8_t* rgba, int w, int h, bool smooth) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : 0x2600);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : 0x2600);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return t;
}

void read_pixels(int w, int h, void* out) { glPixelStorei(0x0D05, 1); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, out); }

void clear(int w, int h) {
    glViewport(0, 0, w, h);
    glClearColor(0, 0, 0, 1);
    glClear(0x4000);
}

void draw_game(int dw, int dh) {
    int gw, gh;
    uint64_t seq;
    const uint32_t* px = core::frame(gw, gh, seq);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    if (gw != tw || gh != th) {
        tw = gw; th = gh;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, tw, th, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        last_seq = ~0ull;
    }
    if (seq != last_seq) {
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, tw, th, GL_BGRA, GL_UNSIGNED_BYTE, px);
        last_seq = seq;
    }
    double par = cfg.tv_aspect ? 8.0 / 7.0 : 1.0;
    double disp_w = gw * par;
    double scale = SDL_min(dw / disp_w, (double)dh / gh);
    if (cfg.integer_scale) scale = SDL_max(1.0, SDL_floor(scale));
    int vw = (int)SDL_lround(disp_w * scale), vh = (int)SDL_lround(gh * scale);
    int ox = (dw - vw) / 2, oy = (dh - vh) / 2;
    glViewport(ox, oy, vw, vh);
    glUseProgram(prog);
    glUniform1i(u_t, 0);
    glUniform2f(u_ts, (float)gw, (float)gh);
    glUniform2f(u_os, (float)vw, (float)vh);
    glUniform2f(u_origin, (float)ox, (float)oy);
    glUniform1i(u_mode, cfg.filter);
    glBindVertexArray(vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glUseProgram(0);
    glViewport(0, 0, dw, dh);
}

}  // namespace video
