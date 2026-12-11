// ---------------------------------------------------------------------------
// Cube Collector 3D - a small game written with modern OpenGL (3.3 core).
//
// Features demonstrated:
//   * Vertex Array / Vertex Buffer / Element Buffer objects
//   * GLSL 3.30 core shaders (uniforms, per-fragment Blinn-Phong lighting, fog)
//   * Procedural grid floor using screen-space derivatives (fwidth)
//   * Depth testing + back-face culling
//   * Frame-rate independent movement (delta time) and smooth camera follow
//
// Controls:
//   W A S D  - move          R - restart (after game over)
//   F1       - wireframe     ESC - quit
// ---------------------------------------------------------------------------
// winmm is only used for PlaySound(); keep windows.h minimal to avoid clashes
// with the OpenGL headers.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "shaders.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>
#include <algorithm>

// ---------------------------------------------------------------------------
// Tunable game constants
// ---------------------------------------------------------------------------
static constexpr int   kWinWidth   = 1280;
static constexpr int   kWinHeight  = 720;
static constexpr float kArenaHalf  = 14.0f;   // playable area: [-14, 14] on X/Z
static constexpr float kPlayerSpeed = 7.5f;
static constexpr int   kItemCount  = 8;
static constexpr int   kEnemyCount = 3;
static constexpr int   kStartLives = 3;
static constexpr float kInvulnTime = 1.5f;    // invulnerability after a hit

// ---------------------------------------------------------------------------
// Globals that the GLFW callbacks need to touch
// ---------------------------------------------------------------------------
static bool gWireframe     = false;
static bool gRestartPressed = false;
static bool gSoundEnabled   = true;

static void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    (void)scancode; (void)mods;
    if (action != GLFW_PRESS) return;

    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
    if (key == GLFW_KEY_R)      gRestartPressed = true;
    if (key == GLFW_KEY_F1)     gWireframe = !gWireframe;
    if (key == GLFW_KEY_M)      gSoundEnabled = !gSoundEnabled;
}

// ---------------------------------------------------------------------------
// Shader helper
// ---------------------------------------------------------------------------
struct ShaderProgram
{
    GLuint id = 0;

    GLint uModel    = -1;
    GLint uViewProj = -1;
    GLint uNormalMat= -1;
    GLint uColor    = -1;
    GLint uLightDir = -1;
    GLint uViewPos  = -1;
    GLint uGridColor= -1;
    GLint uGridScale= -1;
    GLint uEmissive = -1;
    GLint uUseTexture = -1;
    GLint uUVScale   = -1;
    GLint uTexture   = -1;
    GLint uShadowMap = -1;
    GLint uLightViewProj = -1;
    GLint uShadowsEnabled = -1;
};

static GLuint compileShader(GLenum type, const char* source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[shader] compilation failed:\n%s\n", log);
        std::exit(EXIT_FAILURE);
    }
    return shader;
}

static ShaderProgram createProgram(const char* vsSrc, const char* fsSrc)
{
    GLuint vs = compileShader(GL_VERTEX_SHADER, vsSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsSrc);

    ShaderProgram prog;
    prog.id = glCreateProgram();
    glAttachShader(prog.id, vs);
    glAttachShader(prog.id, fs);
    glLinkProgram(prog.id);

    GLint ok = 0;
    glGetProgramiv(prog.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(prog.id, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[shader] link failed:\n%s\n", log);
        std::exit(EXIT_FAILURE);
    }
    glDeleteShader(vs);
    glDeleteShader(fs);

    prog.uModel     = glGetUniformLocation(prog.id, "uModel");
    prog.uViewProj  = glGetUniformLocation(prog.id, "uViewProj");
    prog.uNormalMat = glGetUniformLocation(prog.id, "uNormalMat");
    prog.uColor     = glGetUniformLocation(prog.id, "uColor");
    prog.uLightDir  = glGetUniformLocation(prog.id, "uLightDir");
    prog.uViewPos   = glGetUniformLocation(prog.id, "uViewPos");
    prog.uGridColor = glGetUniformLocation(prog.id, "uGridColor");
    prog.uGridScale = glGetUniformLocation(prog.id, "uGridScale");
    prog.uEmissive  = glGetUniformLocation(prog.id, "uEmissive");
    prog.uUseTexture = glGetUniformLocation(prog.id, "uUseTexture");
    prog.uUVScale    = glGetUniformLocation(prog.id, "uUVScale");
    prog.uTexture    = glGetUniformLocation(prog.id, "uTexture");
    prog.uShadowMap  = glGetUniformLocation(prog.id, "uShadowMap");
    prog.uLightViewProj = glGetUniformLocation(prog.id, "uLightViewProj");
    prog.uShadowsEnabled = glGetUniformLocation(prog.id, "uShadowsEnabled");
    return prog;
}

// ---------------------------------------------------------------------------
// Geometry: one unit cube (24 unique vertices, 36 indices) is reused for every
// object in the scene - only the model matrix changes.
// ---------------------------------------------------------------------------
struct Vertex
{
    glm::vec3 pos;
    glm::vec3 normal;
    glm::vec2 uv;
};

static void buildUnitCube(std::vector<Vertex>& vertices, std::vector<unsigned int>& indices)
{
    const glm::vec3 normals[6] = {
        { 0.0f,  0.0f,  1.0f}, { 0.0f,  0.0f, -1.0f},
        { 1.0f,  0.0f,  0.0f}, {-1.0f,  0.0f,  0.0f},
        { 0.0f,  1.0f,  0.0f}, { 0.0f, -1.0f,  0.0f}
    };

    vertices.clear();
    indices.clear();
    vertices.reserve(24);
    indices.reserve(36);

    for (int f = 0; f < 6; ++f) {
        const glm::vec3 n = normals[f];
        // Pick a tangent that is not parallel to the face normal.
        const glm::vec3 u = (std::fabs(n.x) > 0.5f) ? glm::vec3(0.0f, 1.0f, 0.0f)
                                                    : glm::vec3(1.0f, 0.0f, 0.0f);
        const glm::vec3 v = glm::cross(n, u);
        const glm::vec3 c = n * 0.5f;

        const unsigned int base = static_cast<unsigned int>(vertices.size());
        vertices.push_back({c - u * 0.5f - v * 0.5f, n, glm::vec2(0.0f, 0.0f)});
        vertices.push_back({c + u * 0.5f - v * 0.5f, n, glm::vec2(1.0f, 0.0f)});
        vertices.push_back({c + u * 0.5f + v * 0.5f, n, glm::vec2(1.0f, 1.0f)});
        vertices.push_back({c - u * 0.5f + v * 0.5f, n, glm::vec2(0.0f, 1.0f)});

        // Counter-clockwise winding when seen from outside (needed for culling).
        indices.insert(indices.end(), {base, base + 1, base + 2, base + 2, base + 3, base});
    }
}

// ---------------------------------------------------------------------------
// Small game objects
// ---------------------------------------------------------------------------
struct Item
{
    glm::vec3 pos;
    float spin = 0.0f;
    float bob  = 0.0f;
};

struct Enemy
{
    glm::vec3 pos;
    float spin = 0.0f;
};

// ---------------------------------------------------------------------------
// Draw one cube. scale/pos/rotation build the model matrix, the rest feed the
// shader uniforms.
// ---------------------------------------------------------------------------
static void drawCube(const ShaderProgram& p, const glm::mat4& viewProj,
                     glm::vec3 pos, glm::vec3 scale, float yawRadians,
                     glm::vec3 color, bool emissive, float gridScale = 0.0f,
                     float useTexture = 0.0f, float uvScale = 1.0f)
{
    glm::mat4 model = glm::translate(glm::mat4(1.0f), pos);
    model = glm::rotate(model, yawRadians, glm::vec3(0.0f, 1.0f, 0.0f));
    model = glm::scale(model, scale);

    const glm::mat3 normalMat = glm::transpose(glm::inverse(glm::mat3(model)));

    glUniformMatrix4fv(p.uModel, 1, GL_FALSE, glm::value_ptr(model));
    glUniformMatrix4fv(p.uViewProj, 1, GL_FALSE, glm::value_ptr(viewProj));
    glUniformMatrix3fv(p.uNormalMat, 1, GL_FALSE, glm::value_ptr(normalMat));
    glUniform3fv(p.uColor, 1, glm::value_ptr(color));
    glUniform1f(p.uEmissive, emissive ? 1.0f : 0.0f);
    glUniform1f(p.uGridScale, gridScale);
    glUniform1f(p.uUseTexture, useTexture);
    glUniform1f(p.uUVScale, uvScale);

    glDrawElements(GL_TRIANGLES, 36, GL_UNSIGNED_INT, nullptr);
}

// ---------------------------------------------------------------------------
// Tiny 3x5 pixel font so text can be drawn in screen space without any text
// rendering library. Every "pixel" is just one more cube.
// ---------------------------------------------------------------------------
struct Glyph
{
    char        ch;
    const char* rows[5];
};

static const Glyph kGlyphs[] = {
    {'0', {"111", "101", "101", "101", "111"}},
    {'1', {"010", "110", "010", "010", "111"}},
    {'2', {"111", "001", "111", "100", "111"}},
    {'3', {"111", "001", "111", "001", "111"}},
    {'4', {"101", "101", "111", "001", "001"}},
    {'5', {"111", "100", "111", "001", "111"}},
    {'6', {"111", "100", "111", "101", "111"}},
    {'7', {"111", "001", "001", "001", "001"}},
    {'8', {"111", "101", "111", "101", "111"}},
    {'9', {"111", "101", "111", "001", "111"}},
    {'A', {"111", "101", "111", "101", "101"}},
    {'C', {"111", "100", "100", "100", "111"}},
    {'E', {"111", "100", "111", "100", "111"}},
    {'G', {"111", "100", "101", "101", "111"}},
    {'I', {"111", "010", "010", "010", "111"}},
    {'L', {"100", "100", "100", "100", "111"}},
    {'M', {"101", "111", "111", "101", "101"}},
    {'O', {"111", "101", "101", "101", "111"}},
    {'P', {"111", "101", "111", "100", "100"}},
    {'R', {"111", "101", "111", "110", "101"}},
    {'S', {"111", "100", "111", "001", "111"}},
    {'T', {"111", "010", "010", "010", "010"}},
    {'V', {"101", "101", "101", "101", "010"}},
};

static const Glyph* findGlyph(char ch)
{
    for (const Glyph& g : kGlyphs) {
        if (g.ch == ch) return &g;
    }
    return nullptr;
}

// Draw one character; (x, yTop) is the top-left corner in pixels.
static void drawChar(const ShaderProgram& prog, const glm::mat4& hudViewProj,
                     char ch, float x, float yTop, float pixel, glm::vec3 color)
{
    const Glyph* glyph = findGlyph(ch);
    if (!glyph) return;
    for (int row = 0; row < 5; ++row) {
        for (int col = 0; col < 3; ++col) {
            if (glyph->rows[row][col] != '1') continue;
            drawCube(prog, hudViewProj,
                     glm::vec3(x + col * pixel, yTop - row * pixel, 0.0f),
                     glm::vec3(pixel * 0.9f, pixel * 0.9f, 0.1f),
                     0.0f, color, true);
        }
    }
}

// Draw a string, left to right. Returns the drawn width in pixels.
static float drawText(const ShaderProgram& prog, const glm::mat4& hudViewProj,
                      const char* text, float x, float yTop, float pixel, glm::vec3 color)
{
    float cursor = x;
    for (const char* c = text; *c; ++c) {
        if (*c != ' ') drawChar(prog, hudViewProj, *c, cursor, yTop, pixel, color);
        cursor += pixel * 4.0f;
    }
    return cursor - x;
}

// Width in pixels that drawText() will occupy for a given string / pixel size.
static float textWidth(const char* text, float pixel)
{
    const int length = static_cast<int>(std::strlen(text));
    if (length <= 0) return 0.0f;
    return static_cast<float>(length) * pixel * 4.0f - pixel;
}

// Draw a non-negative integer, left to right. Returns the drawn width in pixels.
static float drawNumber(const ShaderProgram& prog, const glm::mat4& hudViewProj,
                        int value, float x, float yTop, float pixel, glm::vec3 color)
{
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%d", value < 0 ? 0 : value);
    return drawText(prog, hudViewProj, buffer, x, yTop, pixel, color);
}

// ---------------------------------------------------------------------------
// Utility
// ---------------------------------------------------------------------------
static float randomRange(std::mt19937& rng, float lo, float hi)
{
    std::uniform_real_distribution<float> dist(lo, hi);
    return dist(rng);
}

static glm::vec3 randomPointInArena(std::mt19937& rng, float margin)
{
    const float limit = kArenaHalf - margin;
    return glm::vec3(randomRange(rng, -limit, limit), 0.0f, randomRange(rng, -limit, limit));
}

static float distanceXZ(const glm::vec3& a, const glm::vec3& b)
{
    const float dx = a.x - b.x;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dz * dz);
}

// ---------------------------------------------------------------------------
// Minimal audio: every sound is synthesised in code as a 16-bit mono WAV file
// held in memory and played with winmm's PlaySound (no audio library, no files).
// ---------------------------------------------------------------------------
struct SoundClip
{
    std::vector<char> data;   // complete .wav file bytes
};

static SoundClip buildToneWav(const std::vector<std::pair<float, float>>& notes,
                              float volume, float decay, int sampleRate = 22050)
{
    const float twoPi = 6.28318530718f;
    std::vector<short> samples;

    for (const auto& note : notes) {
        const float freq = note.first;
        const float duration = note.second;
        const int count = static_cast<int>(duration * static_cast<float>(sampleRate));

        for (int i = 0; i < count; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(sampleRate);

            // Short attack, exponential decay: sounds "blip"-like instead of clicking.
            const float attack = 0.004f;
            const float envelope = (t < attack) ? (t / attack)
                                                : std::exp(-decay * (t - attack));

            // Fundamental plus a little second harmonic for a brighter tone.
            const float s = std::sin(twoPi * freq * t) +
                            0.35f * std::sin(twoPi * freq * 2.0f * t);
            samples.push_back(static_cast<short>(volume * envelope * s * 12000.0f));
        }
    }

    SoundClip clip;
    const int dataBytes = static_cast<int>(samples.size() * sizeof(short));
    clip.data.assign(static_cast<size_t>(44 + dataBytes), 0);
    char* p = clip.data.data();

    auto put32 = [&](int offset, unsigned int value) {
        std::memcpy(p + offset, &value, 4);
    };
    auto put16 = [&](int offset, unsigned short value) {
        std::memcpy(p + offset, &value, 2);
    };

    std::memcpy(p + 0,  "RIFF", 4);
    put32(4, static_cast<unsigned int>(36 + dataBytes));
    std::memcpy(p + 8,  "WAVE", 4);
    std::memcpy(p + 12, "fmt ", 4);
    put32(16, 16);                                          // fmt chunk size
    put16(20, 1);                                           // PCM
    put16(22, 1);                                           // mono
    put32(24, static_cast<unsigned int>(sampleRate));       // sample rate
    put32(28, static_cast<unsigned int>(sampleRate * 2));   // byte rate
    put16(32, 2);                                           // block align
    put16(34, 16);                                          // bits per sample
    std::memcpy(p + 36, "data", 4);
    put32(40, static_cast<unsigned int>(dataBytes));
    std::memcpy(p + 44, samples.data(), static_cast<size_t>(dataBytes));

    return clip;
}

static void playSound(const SoundClip& clip)
{
    if (clip.data.empty()) return;

#ifdef DEBUG_TRACE
    static FILE* trace = std::fopen("sound_trace.txt", "a");
#endif
    if (!gSoundEnabled) return;

    const BOOL ok = PlaySoundA(reinterpret_cast<LPCSTR>(clip.data.data()), nullptr,
                               SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#ifdef DEBUG_TRACE
    if (trace) {
        std::fprintf(trace, "play=%d bytes=%d\n", static_cast<int>(ok),
                     static_cast<int>(clip.data.size()));
        std::fflush(trace);
    }
#endif
    (void)ok;
}

// ---------------------------------------------------------------------------
// Generates a checkerboard texture in memory (no external image files needed).
// ---------------------------------------------------------------------------
static GLuint createCheckerTexture(int size, int cells, glm::vec3 colorA, glm::vec3 colorB)
{
    std::vector<unsigned char> pixels(static_cast<size_t>(size) * size * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            const int cx = x * cells / size;
            const int cy = y * cells / size;
            glm::vec3 c = (((cx + cy) & 1) == 0) ? colorA : colorB;

            // A little per-pixel variation so the surface does not look flat.
            const float noise = 0.95f + 0.10f * static_cast<float>((x * 13 + y * 7) % 11) / 10.0f;
            c *= noise;

            unsigned char* px = &pixels[(static_cast<size_t>(y) * size + x) * 4];
            px[0] = static_cast<unsigned char>(glm::clamp(c.r * 255.0f, 0.0f, 255.0f));
            px[1] = static_cast<unsigned char>(glm::clamp(c.g * 255.0f, 0.0f, 255.0f));
            px[2] = static_cast<unsigned char>(glm::clamp(c.b * 255.0f, 0.0f, 255.0f));
            px[3] = 255;
        }
    }

    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main()
{
    // --- GLFW / window / OpenGL context ------------------------------------
    glfwSetErrorCallback([](int code, const char* desc) {
        std::fprintf(stderr, "[glfw] error %d: %s\n", code, desc);
    });
    if (!glfwInit()) {
        std::fprintf(stderr, "Failed to initialize GLFW.\n");
        return EXIT_FAILURE;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);

    GLFWwindow* window = glfwCreateWindow(kWinWidth, kWinHeight, "Cube Collector 3D", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "Failed to create a window with an OpenGL 3.3 core context.\n");
        glfwTerminate();
        return EXIT_FAILURE;
    }

    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);                       // vertical sync
    glfwSetKeyCallback(window, keyCallback);

    if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress)) {
        std::fprintf(stderr, "Failed to load OpenGL function pointers.\n");
        return EXIT_FAILURE;
    }

    std::printf("OpenGL %s | renderer: %s\n",
                glGetString(GL_VERSION), glGetString(GL_RENDERER));
    std::printf("Controls: WASD move, F1 wireframe, M mute, R restart, ESC quit\n");

    // --- Sound effects (synthesised in memory, played through winmm) --------
    const SoundClip sndPickup   = buildToneWav({{880.0f, 0.055f}, {1320.0f, 0.080f}}, 0.55f, 34.0f);
    const SoundClip sndHit      = buildToneWav({{180.0f, 0.090f}, {120.0f, 0.150f}}, 0.75f, 16.0f);
    const SoundClip sndGameOver = buildToneWav({{523.0f, 0.120f}, {392.0f, 0.120f}, {262.0f, 0.260f}},
                                               0.70f, 7.0f);
    const SoundClip sndRestart  = buildToneWav({{660.0f, 0.060f}, {990.0f, 0.070f}}, 0.50f, 36.0f);
#ifdef DEBUG_TRACE
    playSound(sndPickup);   // smoke test: proves the synthesised WAV is playable
#endif

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);

    // --- Shaders -----------------------------------------------------------
    ShaderProgram prog = createProgram(kVertexShaderSrc, kFragmentShaderSrc);

    // --- Mesh upload (VAO + VBO + EBO) -------------------------------------
    std::vector<Vertex> vertices;
    std::vector<unsigned int> indices;
    buildUnitCube(vertices, indices);

    GLuint vao = 0, vbo = 0, ebo = 0;
    glGenVertexArrays(1, &vao);
    glGenBuffers(1, &vbo);
    glGenBuffers(1, &ebo);

    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(vertices.size() * sizeof(Vertex)),
                 vertices.data(), GL_STATIC_DRAW);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                 static_cast<GLsizeiptr>(indices.size() * sizeof(unsigned int)),
                 indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, pos)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, normal)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                          reinterpret_cast<void*>(offsetof(Vertex, uv)));

    glBindVertexArray(0);

    // --- Albedo texture (generated in code, no image file needed) ----------
    const GLuint floorTexture = createCheckerTexture(128, 4,
                                                     glm::vec3(0.42f, 0.46f, 0.55f),
                                                     glm::vec3(0.62f, 0.66f, 0.75f));

    // --- Shadow map: depth-only framebuffer + depth texture -----------------
    const int kShadowSize = 2048;
    GLuint shadowFbo = 0, shadowTex = 0;
    glGenFramebuffers(1, &shadowFbo);
    glGenTextures(1, &shadowTex);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, kShadowSize, kShadowSize, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    const float borderColor[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, borderColor);

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::fprintf(stderr, "[shadow] framebuffer is not complete, shadows disabled.\n");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    // Light matrices: an orthographic "camera" placed along the light direction.
    const glm::vec3 lightDir = glm::normalize(glm::vec3(0.45f, 1.00f, 0.35f));
    const glm::mat4 lightView = glm::lookAt(lightDir * 45.0f, glm::vec3(0.0f),
                                            glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 lightProj = glm::ortho(-22.0f, 22.0f, -22.0f, 22.0f, 1.0f, 90.0f);
    const glm::mat4 lightViewProj = lightProj * lightView;

    ShaderProgram depthProg = createProgram(kDepthVertexSrc, kDepthFragmentSrc);


    // --- Game state --------------------------------------------------------
    std::mt19937 rng(1337u);

    glm::vec3 playerPos(0.0f, 0.5f, 0.0f);
    glm::vec3 cameraPos(0.0f, 7.5f, 9.5f);

    std::vector<Item>  items(kItemCount);
    std::vector<Enemy> enemies(kEnemyCount);

    int   score       = 0;
    int   bestScore   = 0;
    int   lives       = kStartLives;
    float invulnTimer = 0.0f;
    bool  gameOver    = false;

    // Fill the initial item / enemy layout.
    auto spawnItems = [&]() {
        for (Item& it : items) {
            glm::vec3 p;
            int guard = 0;
            do {
                p = randomPointInArena(rng, 1.5f);
            } while ((distanceXZ(p, playerPos) < 5.0f ||
                      std::any_of(items.begin(), items.end(), [&](const Item& other) {
                          return distanceXZ(other.pos, p) < 3.0f;
                      })) && ++guard < 64);
            it.pos  = p;
            it.spin = randomRange(rng, 0.0f, 6.28f);
            it.bob  = randomRange(rng, 0.0f, 6.28f);
        }
    };

    auto spawnEnemies = [&]() {
        for (Enemy& en : enemies) {
            glm::vec3 p;
            int guard = 0;
            do {
                p = randomPointInArena(rng, 2.0f);
            } while (distanceXZ(p, playerPos) < 9.0f && ++guard < 64);
            en.pos  = p;
            en.spin = randomRange(rng, 0.0f, 6.28f);
        }
    };

    spawnItems();
    spawnEnemies();

    // --- Window title (acts as the HUD, no font library required) ----------
    int lastShownScore = -1, lastShownLives = -1;
    auto updateTitle = [&]() {
        if (score == lastShownScore && lives == lastShownLives) return;
        char title[192];
        if (gameOver) {
            std::snprintf(title, sizeof(title),
                          "Cube Collector 3D  |  GAME OVER  |  final score %d (best %d) - press R",
                          score, bestScore);
        } else {
            std::snprintf(title, sizeof(title),
                          "Cube Collector 3D  |  score %d  best %d  lives %d",
                          score, bestScore, lives);
        }
        glfwSetWindowTitle(window, title);
        lastShownScore = score;
        lastShownLives = lives;
    };
    updateTitle();

    // --- Fixed scene colors ------------------------------------------------
    const glm::vec3 kPlayerColor (0.25f, 0.72f, 0.95f);
    const glm::vec3 kItemColor   (1.00f, 0.76f, 0.22f);
    const glm::vec3 kEnemyColor  (0.92f, 0.24f, 0.30f);
    const glm::vec3 kFloorColor  (0.11f, 0.12f, 0.16f);
    const glm::vec3 kGridColor   (0.26f, 0.32f, 0.44f);
    const glm::vec3 kWallColor   (0.17f, 0.19f, 0.26f);
    const glm::vec3 kLightDir    (0.45f, 1.00f, 0.35f);

    glUseProgram(prog.id);
    glUniform3fv(prog.uLightDir, 1, glm::value_ptr(glm::normalize(kLightDir)));
    glUniform3fv(prog.uGridColor, 1, glm::value_ptr(kGridColor));

    // Texture units: 0 = albedo texture, 1 = shadow map depth texture.
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, floorTexture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowTex);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(prog.uTexture, 0);
    glUniform1i(prog.uShadowMap, 1);
    glUniformMatrix4fv(prog.uLightViewProj, 1, GL_FALSE, glm::value_ptr(lightViewProj));
    glUniform1f(prog.uShadowsEnabled, 1.0f);

    // Draws everything that can cast a shadow (i.e. everything except the floor).
    // The same traversal is reused for the shadow pass and the main pass.
    auto drawCasters = [&](const ShaderProgram& p, const glm::mat4& vp) {
        const float wallLength = kArenaHalf * 2.0f + 2.0f;
        const float wallHeight = 0.9f;
        drawCube(p, vp, glm::vec3(0.0f, wallHeight * 0.5f, -kArenaHalf - 0.5f),
                 glm::vec3(wallLength, wallHeight, 0.6f), 0.0f, kWallColor, false);
        drawCube(p, vp, glm::vec3(0.0f, wallHeight * 0.5f,  kArenaHalf + 0.5f),
                 glm::vec3(wallLength, wallHeight, 0.6f), 0.0f, kWallColor, false);
        drawCube(p, vp, glm::vec3(-kArenaHalf - 0.5f, wallHeight * 0.5f, 0.0f),
                 glm::vec3(0.6f, wallHeight, wallLength), 0.0f, kWallColor, false);
        drawCube(p, vp, glm::vec3( kArenaHalf + 0.5f, wallHeight * 0.5f, 0.0f),
                 glm::vec3(0.6f, wallHeight, wallLength), 0.0f, kWallColor, false);

        // Collectibles.
        for (const Item& it : items) {
            const float y = 0.9f + std::sin(it.bob) * 0.18f;
            drawCube(p, vp, glm::vec3(it.pos.x, y, it.pos.z),
                     glm::vec3(0.6f, 0.6f, 0.6f), it.spin, kItemColor, true);
        }

        // Enemies.
        for (const Enemy& en : enemies) {
            drawCube(p, vp, glm::vec3(en.pos.x, 0.55f, en.pos.z),
                     glm::vec3(1.1f, 1.1f, 1.1f), en.spin, kEnemyColor, false);
        }

        // Player (blinks while invulnerable).
        const bool blinkHidden = invulnTimer > 0.0f && std::fmod(invulnTimer, 0.2f) < 0.1f;
        if (!blinkHidden) {
            const glm::vec3 playerColor = gameOver ? glm::vec3(0.7f, 0.2f, 0.2f) : kPlayerColor;
            drawCube(p, vp, playerPos, glm::vec3(1.0f, 1.0f, 1.0f), 0.0f, playerColor, false);
        }
    };

    double previousTime = glfwGetTime();

    // --- Main loop ---------------------------------------------------------
    while (!glfwWindowShouldClose(window)) {
        const double now = glfwGetTime();
        float dt = static_cast<float>(now - previousTime);
        previousTime = now;
        dt = std::min(dt, 0.05f);              // clamp after window drags / stalls

        glfwPollEvents();

        // Restart request (only meaningful once the run is over).
        if (gRestartPressed) {
            gRestartPressed = false;
            if (gameOver) {
                gameOver = false;
                score = 0;
                lives = kStartLives;
                invulnTimer = 0.0f;
                playerPos = glm::vec3(0.0f, 0.5f, 0.0f);
                spawnItems();
                spawnEnemies();
                playSound(sndRestart);
            }
        }

        // --- Input ---------------------------------------------------------
        glm::vec3 move(0.0f, 0.0f, 0.0f);
        if (!gameOver) {
            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) move.z -= 1.0f;
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) move.z += 1.0f;
            if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) move.x -= 1.0f;
            if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) move.x += 1.0f;
            if (glm::length(move) > 0.0f) move = glm::normalize(move);
        }

        // --- Update --------------------------------------------------------
        if (!gameOver) {
            playerPos.x += move.x * kPlayerSpeed * dt;
            playerPos.z += move.z * kPlayerSpeed * dt;
            playerPos.x = glm::clamp(playerPos.x, -kArenaHalf + 0.6f, kArenaHalf - 0.6f);
            playerPos.z = glm::clamp(playerPos.z, -kArenaHalf + 0.6f, kArenaHalf - 0.6f);

            if (invulnTimer > 0.0f) invulnTimer -= dt;

            // Collectibles: rotate, float up and down, pick up on contact.
            for (Item& it : items) {
                it.spin += dt * 2.0f;
                it.bob  += dt * 2.6f;
                if (distanceXZ(playerPos, it.pos) < 1.15f) {
                    score += 10;
                    playSound(sndPickup);
                    glm::vec3 p;
                    int guard = 0;
                    do {
                        p = randomPointInArena(rng, 1.5f);
                    } while (distanceXZ(p, playerPos) < 6.0f && ++guard < 64);
                    it.pos = p;
                }
            }

            // Enemies hunt the player, a bit faster as the score grows.
            const float enemySpeed = std::min(1.6f + 0.035f * static_cast<float>(score), 5.5f);
            for (Enemy& en : enemies) {
                en.spin += dt * 1.2f;
                glm::vec3 dir = playerPos - en.pos;
                dir.y = 0.0f;
                const float len = glm::length(dir);
                if (len > 0.001f) {
                    dir /= len;
                    en.pos += dir * enemySpeed * dt;
                }
                en.pos.x = glm::clamp(en.pos.x, -kArenaHalf + 0.8f, kArenaHalf - 0.8f);
                en.pos.z = glm::clamp(en.pos.z, -kArenaHalf + 0.8f, kArenaHalf - 0.8f);

                if (invulnTimer <= 0.0f && distanceXZ(playerPos, en.pos) < 1.35f) {
                    lives -= 1;
                    invulnTimer = kInvulnTime;
                    if (lives <= 0) {
                        lives = 0;
                        gameOver = true;
                        bestScore = std::max(bestScore, score);
                        playSound(sndGameOver);
                    } else {
                        playSound(sndHit);
                        // Push the enemy away so the player gets a moment to breathe.
                        glm::vec3 away = en.pos - playerPos;
                        away.y = 0.0f;
                        if (glm::length(away) < 0.001f) away = glm::vec3(1.0f, 0.0f, 0.0f);
                        en.pos = glm::clamp(playerPos + glm::normalize(away) * 8.0f,
                                            glm::vec3(-kArenaHalf + 1.0f, 0.0f, -kArenaHalf + 1.0f),
                                            glm::vec3( kArenaHalf - 1.0f, 0.0f,  kArenaHalf - 1.0f));
                    }
                }
            }
            updateTitle();
        }

        // Smooth (frame-rate independent) camera follow.
        const glm::vec3 desiredCam = playerPos + glm::vec3(0.0f, 7.5f, 9.5f);
        const float followLerp = 1.0f - std::exp(-6.0f * dt);
        cameraPos += (desiredCam - cameraPos) * followLerp;

        // --- Render --------------------------------------------------------
#ifdef DEBUG_TRACE
        {
            static int traceCounter = 0;
            if (++traceCounter % 15 == 0) {
                static FILE* traceFile = std::fopen("trace.txt", "a");
                if (traceFile) {
                    std::fprintf(traceFile, "pos=%.2f,%.2f score=%d lives=%d over=%d\n",
                                 playerPos.x, playerPos.z, score, lives, gameOver ? 1 : 0);
                    std::fflush(traceFile);
                }
            }
        }
#endif
        int fbWidth = 0, fbHeight = 0;
        glfwGetFramebufferSize(window, &fbWidth, &fbHeight);
        if (fbHeight <= 0) {                   // window minimised
            glfwSwapBuffers(window);
            continue;
        }

        glViewport(0, 0, fbWidth, fbHeight);
        glClearColor(0.05f, 0.06f, 0.09f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        glPolygonMode(GL_FRONT_AND_BACK, gWireframe ? GL_LINE : GL_FILL);

        const float aspect = static_cast<float>(fbWidth) / static_cast<float>(fbHeight);
        const glm::mat4 view = glm::lookAt(cameraPos,
                                           playerPos + glm::vec3(0.0f, 0.5f, 0.0f),
                                           glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::mat4 proj = glm::perspective(glm::radians(50.0f), aspect, 0.1f, 120.0f);
        const glm::mat4 viewProj = proj * view;

        glUniform3fv(prog.uViewPos, 1, glm::value_ptr(cameraPos));

        glBindVertexArray(vao);

        // --- Pass 1: shadow map (depth only, seen from the light) ------------
        glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
        glViewport(0, 0, kShadowSize, kShadowSize);
        glClear(GL_DEPTH_BUFFER_BIT);
        glUseProgram(depthProg.id);
        glUniformMatrix4fv(depthProg.uViewProj, 1, GL_FALSE, glm::value_ptr(lightViewProj));
        glCullFace(GL_FRONT);                  // render back faces to reduce shadow acne
        drawCasters(depthProg, lightViewProj);
        glCullFace(GL_BACK);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        // --- Pass 2: forward shading into the window ------------------------
        glViewport(0, 0, fbWidth, fbHeight);
        glUseProgram(prog.id);
        glUniform3fv(prog.uViewPos, 1, glm::value_ptr(cameraPos));

        // Floor: the unit cube scaled into a thin slab; it samples the albedo
        // texture and gets the procedural grid lines on top.
        drawCube(prog, viewProj, glm::vec3(0.0f, -0.05f, 0.0f),
                 glm::vec3(kArenaHalf * 2.0f + 2.0f, 0.1f, kArenaHalf * 2.0f + 2.0f),
                 0.0f, kFloorColor, false, 2.0f, 1.0f, 12.0f);

        drawCasters(prog, viewProj);

        // --- HUD pass ------------------------------------------------------
        // Orthographic pixel-space projection drawn on top of the 3D scene.
        glDisable(GL_DEPTH_TEST);
        const glm::mat4 hudViewProj =
            glm::ortho(0.0f, static_cast<float>(fbWidth), 0.0f, static_cast<float>(fbHeight),
                       -1.0f, 1.0f);
        const float pixel = std::floor(static_cast<float>(fbHeight) / 55.0f);

        glBindVertexArray(vao);

        const float hudTop = static_cast<float>(fbHeight) - 30.0f;
        const float scoreLabelWidth = drawText(prog, hudViewProj, "SCORE", 32.0f, hudTop, pixel,
                                               glm::vec3(0.75f, 0.80f, 0.90f));
        drawNumber(prog, hudViewProj, score, 32.0f + scoreLabelWidth + pixel * 2.0f,
                   hudTop, pixel, kItemColor);

        // Remaining lives as small player-colored squares in the top-right corner.
        for (int i = 0; i < lives; ++i) {
            drawCube(prog, hudViewProj,
                     glm::vec3(static_cast<float>(fbWidth) - 40.0f - i * pixel * 3.0f,
                               static_cast<float>(fbHeight) - 45.0f, 0.0f),
                     glm::vec3(pixel * 1.8f, pixel * 1.8f, 0.1f),
                     0.0f, kPlayerColor, true);
        }

        // Game over banner, centered horizontally.
        if (gameOver) {
            const float big = pixel * 2.2f;
            const float bannerY = static_cast<float>(fbHeight) * 0.55f;
            drawText(prog, hudViewProj, "GAME OVER",
                     (static_cast<float>(fbWidth) - textWidth("GAME OVER", big)) * 0.5f,
                     bannerY, big, glm::vec3(1.0f, 0.35f, 0.35f));
            drawText(prog, hudViewProj, "PRESS R TO RESTART",
                     (static_cast<float>(fbWidth) - textWidth("PRESS R TO RESTART", pixel)) * 0.5f,
                     bannerY - big * 8.0f, pixel, glm::vec3(0.8f, 0.85f, 0.95f));
        }
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);

        glfwSwapBuffers(window);
    }

    // --- Cleanup -----------------------------------------------------------
    glDeleteFramebuffers(1, &shadowFbo);
    glDeleteTextures(1, &shadowTex);
    glDeleteTextures(1, &floorTexture);
    glDeleteProgram(depthProg.id);
    glDeleteBuffers(1, &ebo);
    glDeleteBuffers(1, &vbo);
    glDeleteVertexArrays(1, &vao);
    glDeleteProgram(prog.id);
    glfwDestroyWindow(window);
    glfwTerminate();
    return EXIT_SUCCESS;
}
