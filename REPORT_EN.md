# Cube Collector 3D — Semester Project Report

**Course:** Computer Graphics Programming
**Project type:** Semester project (small game built with modern OpenGL)
**Author:** Xuefan Zhang — Neptun code: P51W1R
**Platform:** Windows 10/11, C++17, OpenGL 3.3 Core Profile
**Deliverable:** `CubeCollector.exe` (self-contained executable) + full source code

---

## 1. Introduction

The assignment asks for a small game-like program that **must be implemented with modern
OpenGL**. This report describes *Cube Collector 3D*, a third-person 3D survival/collection
game. The player controls a blue cube on a bounded arena, collects glowing golden cubes for
points, and is chased by red cubes that take away one life on contact. The game ends when all
three lives are lost.

The main design decision was to keep the project small enough to be explained completely,
while still using a real modern OpenGL pipeline: no fixed-function calls, no immediate mode
(`glBegin`/`glEnd`), no `glMatrixMode`, and no deprecated helper libraries.

## 2. How the project satisfies the requirements

| Requirement | How it is satisfied |
|---|---|
| Runnable game software | `CubeCollector.exe` — a complete playable game with score, lives, win/lose state and restart |
| Platform / language / IDE free | C++17, GLFW window + OpenGL 3.3 Core, built with MinGW-w64 g++ via `build.bat` (CMake file also provided) |
| **Must use modern OpenGL** | Core Profile 3.3 context, GLSL `#version 330 core` shaders, VAO/VBO/EBO, uniform-based matrices, framebuffer objects, shadow mapping, texture sampling |
| Team size ≤ 3 | Single-author project |

## 3. Third-party libraries

| Library | Purpose | Why it is not "old OpenGL" |
|---|---|---|
| GLFW 3.4 | Window, OpenGL context, keyboard input | Only creates a *core* context; it does not draw anything |
| GLAD (gl 3.3 core) | Loads OpenGL function pointers at runtime | Generated loader for the core profile |
| GLM 1.0.1 | Vector/matrix math (`mat4`, `perspective`, `lookAt`, `ortho`) | Header-only replacement for the removed fixed-function matrix stack |

All three are vendored inside `third_party/`, so the project builds without any package
manager. Shaders are embedded in the binary as raw string literals (`src/shaders.h`), so the
executable has no external asset dependency.

## 4. Program structure

```
main.cpp
├── Shader helpers            compileShader(), createProgram(), ShaderProgram (cached uniform locations)
├── Geometry                  buildUnitCube()  -> 24 vertices, 36 indices, position + normal + uv
├── Asset generation          createCheckerTexture()  -> procedural albedo texture
├── Drawing                   drawCube(program, viewProj, position, scale, yaw, color, ...)
├── HUD text                  3x5 pixel font, drawChar() / drawText() / drawNumber()
└── main()
    ├── GLFW window + OpenGL 3.3 core context + GLAD init
    ├── VAO / VBO / EBO upload, vertex attribute layout
    ├── Shadow map FBO + depth texture + light matrices
    ├── Game state (player, items, enemies, score, lives, timers)
    └── Main loop: events -> input -> update -> shadow pass -> forward pass -> HUD pass
```

**Key architectural idea:** the whole scene — floor, arena walls, player, collectibles,
enemies and even the HUD characters — is drawn from **one unit cube mesh**. Only the model
matrix changes (translate / rotate / scale). This keeps a single VBO/EBO alive for the entire
frame and makes the render code very compact, while still producing a varied 3D scene.

## 5. Rendering pipeline

Each frame is rendered in three passes.

### Pass 1 — Shadow map (depth only)

1. A 2048×2048 depth texture is attached to a framebuffer object
   (`GL_DEPTH_COMPONENT24`, `glDrawBuffer(GL_NONE)`).
2. An orthographic "light camera" is built from the light direction:
   `lightView = lookAt(lightDir * 45, 0, up)`, `lightProj = ortho(-22, 22, -22, 22, 1, 90)`.
3. All shadow casters (walls, items, enemies, player) are drawn with a minimal depth-only
   shader (`kDepthVertexSrc` / `kDepthFragmentSrc`). Only positions and MVP matrices are used.
4. Back-face culling is inverted (`glCullFace(GL_FRONT)`) during this pass to reduce shadow
   acne on thin geometry.

### Pass 2 — Forward shading (main 3D pass)

The main program (`kVertexShaderSrc` / `kFragmentShaderSrc`) shades every object with:

* **Blinn-Phong lighting**: one directional light, ambient term, half-vector specular term.
* **Shadow lookup**: world position is projected into light clip space, converted to
  `[0,1]` texture coordinates, and compared against the stored depth with a slope-scaled
  bias and a **3×3 PCF** kernel (`shadowFactor()`), giving soft shadow edges.
* **Texture mapping**: the floor multiplies its albedo by a procedurally generated
  checkerboard texture (128×128 RGBA, mipmapped, `GL_REPEAT`, UV tiling factor 12).
* **Procedural grid**: the floor also draws grid lines computed from world position with
  `fwidth()` screen-space derivatives, so line width stays constant with distance.
* **Distance fog**: colour is blended towards the background colour based on camera distance,
  which hides the arena border and adds depth.

### Pass 3 — HUD (2D overlay)

Depth testing is disabled and an orthographic projection in pixel space
(`ortho(0, width, 0, height)`) is used. Score text and the game-over banner are drawn with a
tiny 3×5 pixel font; every font "pixel" is again a scaled cube drawn with the same program in
its unlit (`uEmissive = 1`) branch. Remaining lives are shown as small blue squares.

## 6. Modern OpenGL features checklist

| Feature | Where |
|---|---|
| Core Profile 3.3 context | `glfwWindowHint` before `glfwCreateWindow` |
| GLSL 330 vertex + fragment shaders, compiled and linked at runtime with error logs | `compileShader()`, `createProgram()` |
| VAO + VBO + EBO | mesh upload block in `main()` |
| Vertex attributes: position (0), normal (1), uv (2) | `glVertexAttribPointer` calls |
| Uniforms for model / view-projection / normal matrix | `drawCube()` |
| Normal matrix = transpose(inverse(mat3(model))) | `drawCube()` |
| Framebuffer object + depth texture (render to texture) | shadow map setup in `main()` |
| Shadow mapping with PCF | Pass 1 + `shadowFactor()` |
| Texture sampling | `uTexture`, `uUseTexture`, `uUVScale` |
| Depth test, back-face culling, `glFrontFace(GL_CCW)` | `main()` init |
| Wireframe debug mode | `glPolygonMode` + `F1` |
| Frame-rate independent simulation | `dt` from `glfwGetTime()`, clamped to 50 ms |

## 7. Game logic

* **Player**: moves on the XZ plane with `WASD`, speed 7.5 units/s, clamped to the arena.
* **Camera**: third-person follow camera at `player + (0, 7.5, 9.5)`, smoothed with a
  frame-rate independent exponential lerp (`1 - exp(-6·dt)`).
* **Collectibles** (8): rotate and bob; on contact (XZ distance < 1.15) the score increases by
  10 and the item respawns at least 6 units away from the player.
* **Enemies** (3): steer towards the player every frame; speed grows with score from
  1.6 to 5.5 units/s. On contact (distance < 1.35) one life is lost, the player gets 1.5 s of
  invulnerability (blinking), and the enemy is teleported 8 units away.
* **Game over**: at 0 lives the simulation freezes, the best score is recorded, a banner is
  drawn and `R` restarts the run.
* **Randomness**: `std::mt19937` seeded with a constant, so spawns are reproducible for
  testing.

### 7.1 Sound effects

No audio library or asset file is used. At start-up the program **synthesises four short WAV
files in memory** (`buildToneWav()`): a raw 16-bit mono PCM stream with a short attack and an
exponential decay envelope is produced, a 44-byte RIFF/WAVE header is written in front of it,
and the finished buffer is played through `PlaySoundA(..., SND_MEMORY | SND_ASYNC)` from
`winmm`:

| Event | Sound | Notes |
|---|---|---|
| Picking up a cube | two ascending blips (880 → 1320 Hz) | bright, short |
| Being hit | descending low buzz (180 → 120 Hz) | warns the player |
| Game over | three descending tones (523 → 392 → 262 Hz) | classic "fail" motif |
| Restart | two quick high blips (660 → 990 Hz) | confirms the reset |

`M` toggles mute at runtime (`gSoundEnabled`). Because the WAV buffers are built once and kept
alive for the whole run, playback costs no allocation and does not need a separate audio
thread.

## 8. Controls

| Key | Action |
|---|---|
| `W` `A` `S` `D` | Move the player |
| `F1` | Toggle wireframe (shows the triangle structure clearly) |
| `M` | Toggle sound on/off |
| `R` | Restart after game over |
| `Esc` | Quit |

The window title also shows score / best score / lives, which is useful during debugging.

## 9. Building and running

Run `CubeCollector.exe` directly (it is statically linked, no DLLs needed).
To rebuild, double-click `build.bat`, which calls the bundled portable compiler:

```
g++ -std=c++17 -O2 -Isrc -Ithird_party/glad/include -Ithird_party/glfw/include -Ithird_party/glm
    src/main.cpp third_party/glad/src/glad.c
    -Lthird_party/glfw/lib-mingw-w64 -lglfw3 -lopengl32 -lgdi32
    -static -static-libgcc -static-libstdc++ -o CubeCollector.exe
```

A `CMakeLists.txt` is included for IDE-based builds (CLion / Visual Studio / VS Code).

## 10. Testing performed

| Test | Result |
|---|---|
| Build with GCC 16.2 (`-O2`, static link) | Compiles without warnings from project code |
| Window + OpenGL 3.3 core context creation | Runs at 1280×720 with vsync |
| Shader compilation / linking | No errors; error logs would print shader source info to stderr |
| Shadow framebuffer completeness | `GL_FRAMEBUFFER_COMPLETE` verified by `glCheckFramebufferStatus` |
| Movement and arena clamping | Player stops exactly at ±13.4 on both axes |
| Collection (+10), score HUD update | Verified: score increments, item respawns |
| Enemy collision, life loss, invulnerability, game over | Verified: 3 hits → GAME OVER banner |
| Restart with `R` | Resets score, lives, positions |
| Wireframe mode (`F1`) | Toggles `GL_LINE` / `GL_FILL` |
| Sound playback | All four clips verified: `PlaySound` returned `TRUE` for each generated WAV (pickup 5.9 KB, hit 10.6 KB, game over 22 KB) |

## 11. Limitations and possible extensions

* Text is drawn with a hand-made 3×5 font; a real font renderer (FreeType) would allow
  proportional, anti-aliased text.
* The shadow map uses one directional light with a fixed orthographic frustum, so shadows would
  need cascades for a much larger world.
* All geometry is cuboid; an OBJ loader would allow more interesting models.
* Sound is mono, 22 kHz and plays one clip at a time (`PlaySound` interrupts the previous
  sound). A mixer (`waveOut` / miniaudio) would allow overlapping effects and background music.
* Rendering is immediate per-object (`glDrawElements` per cube). For many objects,
  instancing (`glDrawElementsInstanced`) or batching would be the next optimisation.

## 12. Conclusion

The project is a complete, playable game implemented purely with modern OpenGL: an explicit
vertex pipeline, custom GLSL shaders, framebuffer-based shadow mapping, texture sampling,
multiple render passes and an orthographic HUD — while remaining compact enough (about 800
lines of C++) to be fully explained and defended during the oral exam.
