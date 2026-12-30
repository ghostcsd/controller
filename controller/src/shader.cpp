// Warm post-processing filter. Runs inside ImGui's renderer, which restores the game's GL state afterwards.
#include <windows.h>
#include <GL/gl.h>
#include <cstring>
#include "shader.h"
#include "modules.h"

namespace {
template <class F> void Load(F& f, const char* name) { f = reinterpret_cast<F>(wglGetProcAddress(name)); }
GLuint(APIENTRY* createShader)(GLenum); void(APIENTRY* shaderSource)(GLuint, GLsizei, const char* const*, const GLint*);
void(APIENTRY* compileShader)(GLuint); GLuint(APIENTRY* createProgram)(); void(APIENTRY* attachShader)(GLuint, GLuint);
void(APIENTRY* linkProgram)(GLuint); void(APIENTRY* getProgramiv)(GLuint, GLenum, GLint*); void(APIENTRY* useProgram)(GLuint);
GLint(APIENTRY* uniformLocation)(GLuint, const char*); void(APIENTRY* uniform4f)(GLint, float, float, float, float);
void(APIENTRY* genVertexArrays)(GLsizei, GLuint*); void(APIENTRY* bindVertexArray)(GLuint);
void(APIENTRY* activeTexture)(GLenum); void(APIENTRY* bindSampler)(GLuint, GLuint); void(APIENTRY* generateMipmap)(GLenum);

const char* kVertex = R"(#version 150
out vec2 uv;
void main() {
    uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
})";
const char* kFragment = R"(#version 150
in vec2 uv; out vec4 color;
uniform sampler2D screen;
uniform vec4 amount; // warmth, bloom, vignette, sharpen
void main() {
    vec2 px = 1.0 / vec2(textureSize(screen, 0));
    vec3 c = textureLod(screen, uv, 0.0).rgb;
    vec3 blur = (textureLod(screen, uv + vec2(px.x, 0), 0.0).rgb + textureLod(screen, uv - vec2(px.x, 0), 0.0).rgb
               + textureLod(screen, uv + vec2(0, px.y), 0.0).rgb + textureLod(screen, uv - vec2(0, px.y), 0.0).rgb) * 0.25;
    c += (c - blur) * amount.w;
    vec3 glow = vec3(0);
    for (int level = 3; level <= 5; ++level)
        for (int i = 0; i < 4; ++i) {
            vec2 o = vec2(i < 2 ? -1 : 1, (i & 1) == 0 ? -1 : 1) * px * float(1 << level) * 0.6;
            glow += max(textureLod(screen, uv + o, float(level)).rgb - 0.62, 0.0);
        }
    c += glow * 0.22 * amount.y * vec3(1.0, 0.85, 0.65);
    c *= mix(vec3(1), vec3(1.12, 1.01, 0.84), amount.x);
    c = mix(vec3(dot(c, vec3(0.299, 0.587, 0.114))), c, 1.0 + 0.25 * amount.x);
    c *= 1.0 - amount.z * smoothstep(0.35, 0.8, length(uv - 0.5));
    color = vec4(clamp(c, 0.0, 1.0), 1.0);
})";

GLuint program, vao, texture; GLint amountAt; int width, height; bool tried;

bool Create() {
    Load(createShader, "glCreateShader"); Load(shaderSource, "glShaderSource"); Load(compileShader, "glCompileShader");
    Load(createProgram, "glCreateProgram"); Load(attachShader, "glAttachShader"); Load(linkProgram, "glLinkProgram");
    Load(getProgramiv, "glGetProgramiv"); Load(useProgram, "glUseProgram"); Load(uniformLocation, "glGetUniformLocation");
    Load(uniform4f, "glUniform4f"); Load(genVertexArrays, "glGenVertexArrays"); Load(bindVertexArray, "glBindVertexArray");
    Load(activeTexture, "glActiveTexture"); Load(bindSampler, "glBindSampler"); Load(generateMipmap, "glGenerateMipmap");
    program = createProgram();
    const char* sources[] = {kVertex, kFragment};
    const GLenum types[] = {0x8B31, 0x8B30};
    for (int i = 0; i < 2; ++i) {
        GLuint s = createShader(types[i]);
        shaderSource(s, 1, &sources[i], nullptr); compileShader(s); attachShader(program, s);
    }
    linkProgram(program);
    GLint ok = 0; getProgramiv(program, 0x8B82, &ok);
    amountAt = uniformLocation(program, "amount");
    genVertexArrays(1, &vao); glGenTextures(1, &texture);
    return ok != 0;
}
} // namespace

void shader::Apply(const ImDrawList*, const ImDrawCmd*) {
    const Module* m = nullptr;
    for (auto& c : g_categories) for (auto& x : c.modules) if (!strcmp(x.name, "Shaders")) m = &x;
    static bool ok = false;
    if (!m || !m->enabled) return;
    if (!tried) { tried = true; ok = Create(); }
    ImVec2 size = ImGui::GetIO().DisplaySize;
    if (!ok || size.x < 1 || size.y < 1) return;
    activeTexture(0x84C0); bindSampler(0, 0); glBindTexture(GL_TEXTURE_2D, texture);
    if (width != int(size.x) || height != int(size.y)) {
        width = int(size.x); height = int(size.y);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
    }
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height);
    generateMipmap(GL_TEXTURE_2D);
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
    useProgram(program); bindVertexArray(vao);
    uniform4f(amountAt, m->settings[0].value, m->settings[1].value, m->settings[2].value, m->settings[3].value);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
