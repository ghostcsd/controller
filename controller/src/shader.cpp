// Warm post-processing filter. Runs inside ImGui's renderer, which restores the game's GL state afterwards.
#include <windows.h>
#include <GL/gl.h>
#include <cmath>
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
uniform vec4 view;   // yaw, pitch (radians), tan(fov/2), time
uniform vec4 sky;    // aurora, rain
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x), mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
vec3 ray() {
    float sy = sin(view.x), cy = cos(view.x), sp = sin(view.y), cp = cos(view.y);
    vec2 size = vec2(textureSize(screen, 0)), n = (uv - 0.5) * 2.0 * view.z * vec2(size.x / size.y, 1);
    return normalize(vec3(-sy * cp, -sp, cy * cp) + vec3(-cy, 0, -sy) * n.x + vec3(-sy * sp, cp, cy * sp) * n.y);
}
// There is no depth here, so sky is guessed: flat and either very dark or blue.
float skyMask(vec3 c, vec2 px) {
    float rough = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 o = vec2(i < 2 ? (i == 0 ? -3 : 3) : 0, i < 2 ? 0 : (i == 2 ? -3 : 3)) * px;
        rough = max(rough, length(textureLod(screen, uv + o, 0.0).rgb - c));
    }
    float dark = 1.0 - smoothstep(0.08, 0.16, max(c.r, max(c.g, c.b)));
    float blue = smoothstep(0.08, 0.2, c.b - c.r);
    return max(dark, blue) * (1.0 - smoothstep(0.012, 0.04, rough));
}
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
    vec3 d = ray();
    vec3 original = textureLod(screen, uv, 0.0).rgb;
    float skyArea = skyMask(original, px);
    if (sky.z > 0.0) { // turn day into night
        float white = smoothstep(0.6, 0.75, min(original.r, min(original.g, original.b))); // clouds
        skyArea = max(skyArea, white * smoothstep(0.08, 0.2, d.y));
        skyArea *= smoothstep(-0.02, 0.05, d.y);
        vec3 night = mix(vec3(0.03, 0.06, 0.12), vec3(0.004, 0.008, 0.03), clamp(d.y * 1.5, 0.0, 1.0));
        vec3 cell = floor(d * 220.0);
        float star = step(0.9965, hash(cell.xy + cell.z * 37.0));
        night += star * (0.5 + 0.5 * sin(view.w * 2.0 + cell.x)) * smoothstep(0.05, 0.3, d.y);
        c = mix(c * vec3(0.3, 0.36, 0.55), night, skyArea);
    }
    if (sky.x > 0.0 && d.y > 0.06) {
        vec2 p = d.xz / (d.y + 0.25);
        vec3 light = vec3(0);
        for (int i = 0; i < 3; ++i) {
            float wave = p.y * 2.2 + float(i) * 1.7 + 2.5 * noise(p * 0.9 + vec2(view.w * 0.04, i)) + sin(p.x * 1.3 + view.w * 0.15);
            float band = pow(max(0.0, 1.0 - abs(sin(wave))), 5.0);
            float rays = 0.55 + 0.45 * noise(vec2(p.x * 14.0 + view.w * 0.5, i * 9));
            light += mix(vec3(0.1, 1.0, 0.55), vec3(0.6, 0.2, 1.0), float(i) * 0.5) * band * rays;
        }
        c += light * 0.55 * sky.x * smoothstep(0.06, 0.3, d.y) * skyArea;
    }
    if (sky.y > 0.0) {
        float around = atan(d.x, d.z), drops = 0.0;
        for (int i = 0; i < 3; ++i) { // near to far layers
            float columns = 90.0 + float(i) * 70.0;
            float x = (around + uv.y * 0.04) * columns, id = floor(x);
            float fall = uv.y * (3.0 + float(i) * 2.0) + view.w * (5.0 - float(i)) + hash(vec2(id, i)) * 10.0;
            float streak = smoothstep(0.65, 1.0, fract(fall)) * step(1.0 - 0.5 * sky.y, hash(vec2(id, floor(fall))));
            drops += streak * (1.0 - smoothstep(0.05, 0.22, abs(fract(x) - 0.5))) * (0.5 - float(i) * 0.12);
        }
        c = mix(c, c * vec3(0.78, 0.83, 0.92), sky.y * 0.6) + vec3(0.65, 0.72, 0.85) * drops;
    }
    color = vec4(clamp(c, 0.0, 1.0), 1.0);
})";

GLuint program, vao, texture; GLint amountAt, viewAt, skyAt; int width, height; bool tried;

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
    viewAt = uniformLocation(program, "view"); skyAt = uniformLocation(program, "sky");
    genVertexArrays(1, &vao); glGenTextures(1, &texture);
    return ok != 0;
}
} // namespace

void shader::Apply(const ImDrawList*, const ImDrawCmd*) {
    auto find = [](const char* name) -> const Module* {
        for (auto& c : g_categories) for (auto& x : c.modules) if (!strcmp(x.name, name) && x.enabled) return &x;
        return nullptr;
    };
    static bool ok = false;
    const Module* m = find("Shaders");
    const Module* aurora = camera.inWorld ? find("Aurora Sky") : nullptr;
    const Module* rain = camera.inWorld ? find("Realistic Rain") : nullptr;
    if (!m && !aurora && !rain) return;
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
    if (m) uniform4f(amountAt, m->settings[0].value, m->settings[1].value, m->settings[2].value, m->settings[3].value);
    else uniform4f(amountAt, 0, 0, 0, 0);
    uniform4f(viewAt, camera.yaw * 0.0174533f, camera.pitch * 0.0174533f,
              std::tan(camera.fov * 0.0087266f), float(ImGui::GetTime()));
    uniform4f(skyAt, aurora ? aurora->settings[0].value : 0, rain ? rain->settings[0].value : 0,
              aurora ? aurora->settings[1].value : 0, 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
