#include "Scene.hpp"

#include "hybrid/ui/Gl.hpp"
#include "hybrid/ui/Faceplate.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace hsc {

using namespace hc::gl;

namespace {

constexpr GLenum kRg32f = 0x8230;

// All geometry is made here from the vertex number and the table of real levels.
// Ridges are drawn from the farthest to the nearest; each one first darkens what is behind it.
constexpr const char* kLinesVertex = R"(#version 330 core
uniform sampler2D uLevels;      // one row per moment: kept, top (0..1)
uniform float uNow;             // the moment at the sharp line, in rows (0 .. rows)
uniform int   uNewest;
uniform vec2  uView;            // design units -> picture
uniform int   uStep;            // columns from one line piece to the next
uniform int   uMode;            // 0 ridges, 1 dust
uniform float uClock;
out vec4 vColor; out vec2 vAt; flat out vec3 vKind;

const int   COLS = 384, ROWS = 256;
const int   EVERY = 4;                      // rows from one ridge to the next
const int   BACK = 30, FRONT = 7;           // ridges behind the sharp line, and in front of it
const vec4  AREA = vec4(546.0, 422.0, 1484.0, 292.0);
const float CX = 1311.0, HALF = 689.0, GROUND = 638.0, FULL = 202.0, HORIZON = 512.0;
const int   PAD = 32;                       // ground beyond 20 Hz and 20 kHz (nothing is measured there)

vec2 level(int c, int row) {
    int in_ = clamp(c, 0, COLS - 1), out_ = abs(c - in_);     // past 20 Hz and 20 kHz the edge runs out to the ground
    return texelFetch(uLevels, ivec2(in_, min(row, uNewest) & (ROWS - 1)), 0).rg * exp(-float(out_ * out_) / 40.0);
}
vec2 levelAt(int c, float row) {
    float r = floor(row);
    return mix(level(c, int(r)), level(c, int(r) + 1), row - r);
}
float depthOf(float age) { return age >= 0.0 ? 1.0 + age * 0.0145 : 1.0 / (1.0 - age * 0.0150); }
float shrink(float age) { return age >= 0.0 ? 1.0 : 0.16 + 0.84 * exp(age / 5.0); }   // the wake in front stays low so it never hides the newest sound
vec2 place(float c, float h, float age) {
    float d = depthOf(age), x = (c / float(COLS - 1)) * 2.0 - 1.0;
    return vec2(CX + x * HALF / d, HORIZON + (GROUND - HORIZON - h * FULL * shrink(age)) / d);
}
float soft(float age) {                     // radius of the blur, design units; none around the newest sound
    return age >= 0.0 ? 3.4 * smoothstep(22.0, 120.0, age) : 7.0 * smoothstep(3.0, 26.0, -age);
}
float fade(float age) { return age >= 0.0 ? mix(1.0, 0.16, smoothstep(0.0, 118.0, age)) * smoothstep(120.0, 104.0, age) : mix(0.9, 0.40, smoothstep(0.0, 26.0, -age)); }

vec3 cyan(float h)   { return mix(vec3(0.002, 0.075, 0.30), vec3(0.010, 0.56, 1.0), smoothstep(0.0, 0.20, h)); }
vec3 orange(float h) { return mix(vec3(1.0, 0.17, 0.003), vec3(1.0, 0.29, 0.010), smoothstep(0.03, 0.3, h)); }

const vec2 CORNER[6] = vec2[6](vec2(0, -1), vec2(1, -1), vec2(1, 1), vec2(0, -1), vec2(1, 1), vec2(0, 1));

void put(vec2 p) {
    vec2 q = (p - AREA.xy) / AREA.zw;
    gl_Position = vec4(q * 2.0 - 1.0, 0.0, 1.0);          // top row first: that is how the panel reads it
}
void none() { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }

// A soft line from a to b. px: its half width in design units.
void line(vec2 a, vec2 b, float px, vec4 ca, vec4 cb) {
    vec2 q = CORNER[gl_VertexID % 6], d = b - a;
    float len = max(length(d), 1e-3);
    d /= len;
    float w = px * 2.6;
    put(mix(a, b, q.x) + vec2(-d.y, d.x) * q.y * w);
    vColor = mix(ca, cb, q.x);
    vAt = vec2(0.0, q.y * 2.6);
    vKind = vec3(1.0, 0.0, 0.0);
}
void bead(vec2 c, float r, vec4 col, float blur) {
    vec2 q = CORNER[gl_VertexID % 6];
    q.x = q.x * 2.0 - 1.0;
    put(c + q * r * 1.5);
    vColor = col;
    vAt = q * 1.5;
    vKind = vec3(2.0, blur, 0.0);
}

float rnd(float n) { return fract(sin(n * 12.9898) * 43758.5453); }

void main() {
    vColor = vec4(0.0); vAt = vec2(0.0); vKind = vec3(0.0);
    int quad = gl_VertexID / 6;
    float hair = 0.62 / uView.x;                              // the thinnest line the picture can show
    if (uMode == 1) {                                         // dust: decoration only, it shows no sound
        float s = float(quad);
        float d = 0.35 + 0.65 * rnd(s + 0.5);
        vec2 p = vec2(rnd(s * 3.1 + 1.0) + uClock * 0.0035 * (rnd(s + 7.0) - 0.4) / d, rnd(s * 5.7 + 2.0) - uClock * 0.004 * rnd(s + 9.0));
        p = AREA.xy + fract(p) * vec2(AREA.z, 190.0);
        float r = mix(9.0, 1.8, smoothstep(0.35, 0.75, d)) * (0.6 + 0.7 * rnd(s + 4.0));
        float a = mix(0.030, 0.13, smoothstep(0.35, 0.95, d)) * (0.65 + 0.35 * sin(uClock * 0.5 * rnd(s + 5.0) + s));
        bead(p, max(r, hair * 1.6), vec4(vec3(0.03, 0.30, 0.75) * a, 0.0), 1.0);
        return;
    }

    // ---- which ridge, which layer, which column ----
    int across = (COLS + 2 * PAD) / uStep, strands = (COLS + 2 * PAD) / 4;   // one thread on every 4th column
    int perRidge = across * 4 + strands * (1 + EVERY);
    int ridge = quad / perRidge, item = quad % perRidge;

    // ridge 0 is the farthest; then ... the sharp line; then the wake towards the viewer
    int base = int(floor(uNow)), last = base - (base % EVERY);  // newest row that carries a ridge
    float age, next;                                            // next: the ridge in front of this one
    bool sharp = ridge == BACK;
    if (ridge < BACK)      { int r = last - (BACK - 1 - ridge) * EVERY; age = uNow - float(r); next = ridge == BACK - 1 ? 0.0 : age - float(EVERY); }
    else if (sharp)        { age = 0.0; next = -(uNow - float(last)); }
    else                   { int r = last - (ridge - BACK - 1) * EVERY; age = -(uNow - float(r)); next = age - float(EVERY); }
    float row = uNow - abs(age);
    float low = shrink(age), blur = soft(age), dim = fade(age), D = depthOf(age);
    float w = max((sharp ? 1.35 : 0.95) / D, hair);
    float wide = sqrt(w * w + blur * blur), thin = w / wide;    // light spread over a wider line gets dimmer

    if (item < across * 4) {
        int layer = item / across, i = item % across;
        int c0 = i * uStep - PAD, c1 = c0 + uStep;
        vec2 h0 = levelAt(c0, row), h1 = levelAt(c1, row);
        vec2 q = CORNER[gl_VertexID % 6];
        float side = q.y * 0.5 + 0.5;
        if (layer == 0) {                                     // the dark body under the ridge: hides what is behind
            vec2 h = q.x < 0.5 ? h0 : h1;
            float c = q.x < 0.5 ? float(c0) : float(c1);
            vec2 p = place(c, h.x, age);
            float foot = HORIZON + (GROUND - HORIZON) / D + 3.0;
            float solid = age >= 0.0 ? 0.93 : 0.60;
            p.y = mix(p.y, max(foot, p.y), side);
            put(p);
            vec3 glow = cyan(h.x) * (sharp ? 0.020 : 0.012) * dim * (1.0 - side) * smoothstep(0.02, 0.3, h.x);
            vColor = vec4(glow, solid * (sharp ? 0.94 : 1.0));
        } else if (layer == 1) {                              // what is being cut: orange from the kept level up to what came in
            if (h0.y - h0.x + h1.y - h1.x <= 0.0) { none(); return; }
            vec2 h = q.x < 0.5 ? h0 : h1;
            float c = q.x < 0.5 ? float(c0) : float(c1);
            put(place(c, mix(h.x, h.y, side), age));
            float a = (sharp ? 0.16 : 0.085) * dim * mix(0.25, 1.0, side);
            vColor = vec4(orange(h.y) * a, 0.80);
        } else if (layer == 2) {                              // the top of the kept sound
            float b0 = (0.07 + 3.0 * h0.x) * dim * thin, b1 = (0.07 + 3.0 * h1.x) * dim * thin;
            if (sharp) { b0 = 0.8 + 2.8 * h0.x; b1 = 0.8 + 2.8 * h1.x; }
            line(place(float(c0), h0.x, age), place(float(c1), h1.x, age), wide, vec4(cyan(h0.x) * b0, 0.9 * thin), vec4(cyan(h1.x) * b1, 0.9 * thin));
        } else {                                              // the top of what came in, only where something was cut
            float g0 = smoothstep(0.0, 0.030, (h0.y - h0.x) * low), g1 = smoothstep(0.0, 0.030, (h1.y - h1.x) * low);
            if (g0 + g1 <= 0.0) { none(); return; }
            float k = (sharp ? 2.6 : 1.7) * dim * thin;
            line(place(float(c0), h0.y, age), place(float(c1), h1.y, age), wide, vec4(orange(h0.y) * k * g0, 0.9 * g0 * thin), vec4(orange(h1.y) * k * g1, 0.9 * g1 * thin));
        }
        return;
    }

    // ---- threads that run from ridge to ridge along time, with a dot at every row ----
    item -= across * 4;
    int s = item % strands, part = item / strands;
    int c = s * 4 - PAD;
    if (sharp && uNow - float(last) < 0.02) { none(); return; }
    float a0 = age, a1 = next;
    if (ridge == BACK + FRONT) { none(); return; }
    vec2 h0 = levelAt(c, uNow - abs(a0)), h1 = levelAt(c, uNow - abs(a1));
    if (part == 0) {
        float k = 0.20 * dim * thin;
        line(place(float(c), h0.x, a0), place(float(c), h1.x, a1), max(wide * 0.7, hair * 0.8), vec4(cyan(h0.x) * k * (0.14 + 4.6 * h0.x), 0.0), vec4(cyan(h1.x) * k * (0.14 + 4.6 * h1.x), 0.0));
        return;
    }
    // dots: on the ridge and at the rows up to the next one
    float t = float(part - 1) / float(EVERY), a = mix(a0, a1, t);
    vec2 h = levelAt(c, uNow - abs(a));
    float bl = soft(a), r0 = max(1.75 / depthOf(a), hair * 1.5), r = sqrt(r0 * r0 + bl * bl);
    float light = pow(r0 / r, a < 0.0 ? 0.75 : 1.2) * fade(a);
    float over = part == 1 ? smoothstep(0.0, 0.030, (h.y - h.x) * shrink(a)) : 0.0;
    bool cut = over > 0.3;                // the ridge's own dots go orange on top of a cut
    if (cut) bead(place(float(c), h.y, a), r, vec4(orange(h.y) * 1.9 * light * over, 0.0), step(1.2, bl));
    else bead(place(float(c), h.x, a), r, vec4(cyan(h.x) * light * (part == 1 ? 0.25 + 3.6 * h.x : 0.13 + 3.0 * h.x), 0.0), step(1.2, bl));
}
)";

constexpr const char* kLinesFragment = R"(#version 330 core
in vec4 vColor; in vec2 vAt; flat in vec3 vKind;
out vec4 frag;
void main() {
    float a = 1.0;
    if (vKind.x > 1.5) { float d = length(vAt); a = vKind.y > 0.5 ? 1.0 - smoothstep(0.55, 1.45, d) : exp(-d * d * 2.4) * 1.25; }
    else if (vKind.x > 0.5) a = exp(-vAt.y * vAt.y * 1.6);
    frag = vColor * a;
}
)";

constexpr const char* kPostVertex = R"(#version 330 core
out vec2 vUv;
void main() { vUv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); gl_Position = vec4(vUv * 2.0 - 1.0, 0.0, 1.0); }
)";

constexpr const char* kPostFragment = R"(#version 330 core
in vec2 vUv;
uniform int uMode;
uniform vec2 uTexel;
uniform sampler2D uA; uniform sampler2D uB; uniform sampler2D uC;
out vec4 frag;
const float W[5] = float[](0.2270, 0.1945, 0.1216, 0.0540, 0.0162);
void main() {
    if (uMode == 0) { frag = vec4(texture(uA, vUv).rgb, 1.0); return; }        // smaller
    if (uMode == 1) {                                                           // blur one way
        vec3 s = texture(uA, vUv).rgb * W[0];
        for (int i = 1; i < 5; ++i) s += (texture(uA, vUv + uTexel * float(i) * 1.4).rgb + texture(uA, vUv - uTexel * float(i) * 1.4).rgb) * W[i];
        frag = vec4(s, 1.0);
        return;
    }
    vec3 c = texture(uA, vUv).rgb;
    if (uMode == 3) c += 0.32 * texture(uB, vUv).rgb + 0.30 * texture(uC, vUv).rgb;
    float m = max(max(c.r, c.g), max(c.b, 1e-5)), lit = 1.0 - exp(-m * 1.25);   // bright stays coloured; only the very brightest goes towards white
    c = mix(c / m * lit, vec3(lit), 0.45 * smoothstep(2.6, 7.0, m));
    // the picture melts into the glass at its edges
    vec2 e = smoothstep(vec2(0.0), vec2(0.045, 0.06), vUv) * smoothstep(vec2(0.0), vec2(0.045, 0.05), 1.0 - vUv);
    float a = e.x * e.y;
    frag = vec4(c * a, a * 0.96);
}
)";

GLuint shader(GLenum type, const char* src, std::string* error) {
    const GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, kCompileStatus, &ok);
    if (ok) return s;
    char log[1024]{};
    glGetShaderInfoLog(s, sizeof log - 1, nullptr, log);
    if (error) *error = std::string("3D screen: ") + log;
    glDeleteShader(s);
    return 0;
}
GLuint program(const char* v, const char* f, std::string* error) {
    const GLuint a = shader(kVertexShader, v, error), b = a ? shader(kFragmentShader, f, error) : 0;
    GLuint p = 0;
    if (a && b) {
        p = glCreateProgram();
        glAttachShader(p, a);
        glAttachShader(p, b);
        glLinkProgram(p);
        GLint ok = 0;
        glGetProgramiv(p, kLinkStatus, &ok);
        if (!ok) {
            char log[1024]{};
            glGetProgramInfoLog(p, sizeof log - 1, nullptr, log);
            if (error) *error = std::string("3D screen: ") + log;
            glDeleteProgram(p);
            p = 0;
        }
    }
    if (a) glDeleteShader(a);
    if (b) glDeleteShader(b);
    return p;
}

constexpr int kEvery = 4, kBack = 30, kFront = 7, kPad = 32, kDust = 90;   // the same numbers as in the drawing program above
int ridgeVertices(int step) {
    const int across = (Landscape::kCols + 2 * kPad) / step, strands = (Landscape::kCols + 2 * kPad) / 4;
    return 6 * (kBack + 1 + kFront) * (across * 4 + strands * (1 + kEvery));
}

} // namespace

float Scene::freqX(double hz) noexcept { return kLeft + (kRight - kLeft) * static_cast<float>(std::log(hz / 20.0) / std::log(1000.0)); }
float Scene::levelY(double db) noexcept { return kGround - (kGround - kFull) * static_cast<float>(Landscape::height(db)); }

bool Scene::target(Target& t, int w, int h) {
    drop(t);
    t.w = std::max(1, w);
    t.h = std::max(1, h);
    glGenFramebuffers(1, &t.fbo);
    ::glGenTextures(1, &t.tex);
    ::glBindTexture(GL_TEXTURE_2D, t.tex);
    ::glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kRgba16f), t.w, t.h, 0, GL_RGBA, kHalfFloat, nullptr);
    ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, kClampToEdge);
    ::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, kClampToEdge);
    glBindFramebuffer(kFramebuffer, t.fbo);
    glFramebufferTexture2D(kFramebuffer, kColorAttachment0, GL_TEXTURE_2D, t.tex, 0);
    const bool ok = glCheckFramebufferStatus(kFramebuffer) == kFramebufferComplete;
    glBindFramebuffer(kFramebuffer, 0);
    return ok;
}
void Scene::drop(Target& t) noexcept {
    if (t.fbo) glDeleteFramebuffers(1, &t.fbo);
    if (t.tex) ::glDeleteTextures(1, &t.tex);
    t = {};
}

bool Scene::init(std::string* error) {
    shutdown();
    while (::glGetError() != GL_NO_ERROR) {}
    lines_ = program(kLinesVertex, kLinesFragment, error);
    post_ = lines_ ? program(kPostVertex, kPostFragment, error) : 0;
    if (!post_) { shutdown(); return false; }
    glUseProgram(lines_);
    glUniform1i(glGetUniformLocation(lines_, "uLevels"), 0);
    uNow_ = glGetUniformLocation(lines_, "uNow");
    uNewest_ = glGetUniformLocation(lines_, "uNewest");
    uView_ = glGetUniformLocation(lines_, "uView");
    uStep_ = glGetUniformLocation(lines_, "uStep");
    uMode_ = glGetUniformLocation(lines_, "uMode");
    uClock_ = glGetUniformLocation(lines_, "uClock");
    glUseProgram(post_);
    glUniform1i(glGetUniformLocation(post_, "uA"), 0);
    glUniform1i(glGetUniformLocation(post_, "uB"), 1);
    glUniform1i(glGetUniformLocation(post_, "uC"), 2);
    uPostMode_ = glGetUniformLocation(post_, "uMode");
    uTexel_ = glGetUniformLocation(post_, "uTexel");
    glGenVertexArrays(1, &vao_);

    ::glGenTextures(1, &data_);
    hc::gl::glActiveTexture(kTexture0);
    ::glBindTexture(GL_TEXTURE_2D, data_);
    ::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    ::glTexImage2D(GL_TEXTURE_2D, 0, static_cast<GLint>(kRg32f), Landscape::kCols, Landscape::kRows, 0, kRg, GL_FLOAT, nullptr);
    for (GLenum p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) ::glTexParameteri(GL_TEXTURE_2D, p, GL_NEAREST);
    if (::glGetError() != GL_NO_ERROR) {
        if (error) *error = "3D screen: the graphics card refused the level table";
        shutdown();
        return false;
    }
    last_ = nullptr;
    return true;
}

bool Scene::resize(float s, Quality q, std::string* error) {
    if (!lines_) return false;
    if (s == scale_ && q == quality_ && scene_.tex) return true;
    scale_ = s;
    quality_ = q;
    const float ss = q == Full && s < 0.8f ? 2.0f : 1.0f;     // small windows are drawn twice as fine, then reduced
    const int w = std::lround(kArea.w * s * ss), h = std::lround(kArea.h * s * ss), fw = std::lround(kArea.w * s), fh = std::lround(kArea.h * s);
    const bool ok = target(scene_, w, h) && target(final_, fw, fh) && target(half_, fw / 2, fh / 2) && target(halfB_, fw / 2, fh / 2) && target(small_, fw / 8, fh / 8) && target(smallB_, fw / 8, fh / 8);
    if (!ok || ::glGetError() != GL_NO_ERROR) {
        if (error) *error = "3D screen: the graphics card has no room for the picture";
        for (Target* t : {&scene_, &half_, &halfB_, &small_, &smallB_, &final_}) drop(*t);
        return false;
    }
    return true;
}

void Scene::upload(const Landscape& land) {
    const std::int64_t to = land.newest();
    std::int64_t from = std::max(uploaded_ + 1, to - Landscape::kRows + 1);
    if (last_ != &land || uploaded_ > to) from = to - Landscape::kRows + 1;
    ::glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (std::int64_t r = from; r <= to; ++r)
        ::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, static_cast<GLint>(r & (Landscape::kRows - 1)), Landscape::kCols, 1, kRg, GL_FLOAT, land.row(r));
    uploaded_ = to;
    last_ = &land;
}

void Scene::draw(const Landscape& land, double clock) {
    if (!ready()) return;
    ::glDisable(GL_SCISSOR_TEST);
    ::glDisable(GL_DEPTH_TEST);
    ::glDisable(kFramebufferSrgb);
    glBindVertexArray(vao_);
    hc::gl::glActiveTexture(kTexture0);
    ::glBindTexture(GL_TEXTURE_2D, data_);
    upload(land);

    glBindFramebuffer(kFramebuffer, scene_.fbo);
    ::glViewport(0, 0, scene_.w, scene_.h);
    ::glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    ::glClear(GL_COLOR_BUFFER_BIT);
    ::glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(lines_);
    // The row numbers grow for ever: hand over small ones that point at the same places in the table.
    const std::int64_t shift = (land.newest() / Landscape::kRows - 4) * Landscape::kRows;
    const int step = quality_ == Full ? 1 : 2;
    glUniform1f(uNow_, static_cast<float>(land.now() - static_cast<double>(shift)));
    glUniform1i(uNewest_, static_cast<int>(land.newest() - shift));
    glUniform2f(uView_, static_cast<float>(scene_.w) / kArea.w, static_cast<float>(scene_.h) / kArea.h);
    glUniform1i(uStep_, step);
    glUniform1f(uClock_, static_cast<float>(std::fmod(clock, 3600.0)));
    glUniform1i(uMode_, 1);
    ::glDrawArrays(GL_TRIANGLES, 0, 6 * kDust);
    glUniform1i(uMode_, 0);
    ::glDrawArrays(GL_TRIANGLES, 0, ridgeVertices(step));

    ::glDisable(GL_BLEND);
    glUseProgram(post_);
    const auto pass = [&](const Target& from, const Target& to, int mode, float dx, float dy) {
        glBindFramebuffer(kFramebuffer, to.fbo);
        ::glViewport(0, 0, to.w, to.h);
        ::glBindTexture(GL_TEXTURE_2D, from.tex);
        glUniform1i(uPostMode_, mode);
        glUniform2f(uTexel_, dx / static_cast<float>(from.w), dy / static_cast<float>(from.h));
        ::glDrawArrays(GL_TRIANGLES, 0, 3);
    };
    const bool soft = quality_ != Light;
    if (soft) {
        pass(scene_, half_, 0, 0, 0);
        pass(half_, halfB_, 1, 1, 0);
        pass(halfB_, half_, 1, 0, 1);
        pass(half_, small_, 0, 0, 0);
        pass(small_, smallB_, 1, 1, 0);
        pass(smallB_, small_, 1, 0, 1);
        hc::gl::glActiveTexture(kTexture0 + 1); ::glBindTexture(GL_TEXTURE_2D, half_.tex);
        hc::gl::glActiveTexture(kTexture0 + 2); ::glBindTexture(GL_TEXTURE_2D, small_.tex);
        hc::gl::glActiveTexture(kTexture0);
    }
    pass(scene_, final_, soft ? 3 : 2, 0, 0);
    glBindFramebuffer(kFramebuffer, 0);
    ::glEnable(GL_BLEND);
}

void Scene::place(hc::ui::Renderer& r) const {
    if (!ready()) return;
    hc::gl::glActiveTexture(kTexture0);                                // the renderer's first picture slot, which this panel does not use
    ::glBindTexture(GL_TEXTURE_2D, final_.tex);
    r.chassis({0, 0, hc::ui::plate::kWidth, hc::ui::plate::kHeight}, kArea);
}

void Scene::drawPlain(hc::ui::Renderer& r, const Landscape& land) {
    using hc::ui::Blend;
    using hc::ui::Rgba;
    constexpr int kStep = 3, kN = Landscape::kCols / kStep + 1, kEach = 8;
    const auto now = static_cast<std::int64_t>(std::floor(land.now()));
    r.pushClip(kArea);
    r.fillRound(kArea, 4, {0, 0, 0, 1}, Blend::Over);
    std::array<float, kN> x{}, kept{}, top{};
    for (std::int64_t i = 14; i >= 0; --i) {
        const std::int64_t row = i == 0 ? now : now - now % kEach - (i - 1) * kEach;
        const float age = i == 0 ? 0.0f : static_cast<float>(land.now() - static_cast<double>(row)), d = 1 + age * 0.0145f, dim = std::max(0.18f, 1 - age / 130);
        const float* h = land.row(row);
        const float ground = 512 + (kGround - 512) / d;
        for (int c = 0; c < kN; ++c) {
            const int k = std::min(c * kStep, Landscape::kCols - 1);
            x[static_cast<std::size_t>(c)] = 1311 + (static_cast<float>(k) / (Landscape::kCols - 1) * 2 - 1) * 689 / d;
            float a = 0, b = 0;                                // the highest of the columns this point stands for: no peak is skipped
            for (int j = std::max(0, k - kStep / 2); j <= std::min(Landscape::kCols - 1, k + kStep / 2); ++j)
                if (h[2 * j + 1] >= b) { a = h[2 * j]; b = h[2 * j + 1]; }
            kept[static_cast<std::size_t>(c)] = ground - a * (kGround - kFull) / d;
            top[static_cast<std::size_t>(c)] = ground - b * (kGround - kFull) / d;
        }
        for (std::size_t c = 0; c + 1 < x.size(); ++c) {
            const float xs[4] = {x[c], x[c + 1], x[c + 1], x[c]}, body[4] = {kept[c], kept[c + 1], ground + 2, ground + 2}, cut[4] = {top[c], top[c + 1], kept[c + 1], kept[c]};
            const Rgba dark{0, 0.004f, 0.012f, 0.92f}, orange{0.55f, 0.16f, 0.01f, 0.75f * dim};
            const Rgba bodies[4] = {dark, dark, dark, dark}, cuts[4] = {orange, orange, orange, orange};
            r.colorQuad(xs, body, bodies);
            if (top[c] < kept[c] || top[c + 1] < kept[c + 1]) r.colorQuad(xs, cut, cuts);
        }
        r.polyline(x.data(), kept.data(), kN, i ? 2.0f : 3.0f, {0.02f, 0.16f, 0.36f, dim}, Blend::Over, false);        // the ground
        for (std::size_t c = 0; c + 1 < x.size(); ++c)
            if (std::min(kept[c], kept[c + 1]) < ground - 1.5f) r.polyline(&x[c], &kept[c], 2, i ? 2.0f : 3.0f, {0.13f, 0.83f, 0.96f, dim}, Blend::Over, i == 0);
        for (std::size_t c = 0; c + 1 < x.size(); ++c)
            if (top[c] < kept[c] - 0.5f || top[c + 1] < kept[c + 1] - 0.5f) r.polyline(&x[c], &top[c], 2, i ? 2.0f : 3.0f, {1.0f, 0.62f, 0.11f, dim}, Blend::Over, i == 0);
    }
    r.popClip();
}

void Scene::shutdown() noexcept {
    if (!glDeleteProgram) return;                              // GL was never loaded
    for (Target* t : {&scene_, &half_, &halfB_, &small_, &smallB_, &final_}) drop(*t);
    if (data_) { ::glDeleteTextures(1, &data_); data_ = 0; }
    if (vao_) { glDeleteVertexArrays(1, &vao_); vao_ = 0; }
    if (lines_) { glDeleteProgram(lines_); lines_ = 0; }
    if (post_) { glDeleteProgram(post_); post_ = 0; }
    scale_ = 0;
    last_ = nullptr;
}

} // namespace hsc
