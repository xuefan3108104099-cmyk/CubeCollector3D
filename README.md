# Cube Collector 3D — a small game built with modern OpenGL

**English** | [中文](README.zh-CN.md)

A small 3D game written with **modern OpenGL (3.3 Core Profile)**, made as the semester project
for the *Computer Graphics Programming* course: a playable game that **must** be implemented with
modern OpenGL — no fixed-function pipeline anywhere.

- Language / platform: C++17 / Windows
- Graphics API: OpenGL 3.3 Core (GLSL 330, no fixed-function pipeline)
- Dependencies: GLFW 3.4, GLAD (GL 3.3 core loader), GLM (math), all vendored in `third_party/`
- Build output: `CubeCollector.exe` — statically linked, ~1 MB, double-click and play, no DLLs needed

![screenshot](screenshot.png)

---

## 1. Run it

**Option A (easiest):** double-click `CubeCollector.exe`

**Option B:** double-click `run.bat`

> Requires a GPU driver that supports OpenGL 3.3 or higher (any discrete GPU or integrated GPU
> made after ~2010). On hybrid-graphics laptops it runs on either the discrete or the integrated
> GPU, both are fine.

## 2. How to play

| Key | Action |
|-----|--------|
| `W` `A` `S` `D` | Move the blue cube |
| `F1` | Toggle wireframe (handy for showing the triangle structure) |
| `M` | Toggle sound on/off |
| `R` | Restart after game over |
| `ESC` | Quit |

Rules:

- Pick up a **glowing golden cube** → +10 points
- Touching a **red cube** costs one life (3 lives total; 1.5 s of blinking invulnerability after a hit)
- The higher the score, the faster the red cubes chase you
- Out of lives → GAME OVER, press `R` to restart
- Score is shown top-left, remaining lives as small blue squares top-right

## 3. Modern OpenGL features used

| Feature | Where |
|---|---|
| OpenGL 3.3 Core context (`glfwWindowHint`) | `main.cpp` — start of `main()` |
| VAO / VBO / EBO vertex data management | `main.cpp` — `buildUnitCube()` + upload block |
| Vertex attribute pointers (position / normal / UV) | same place |
| GLSL 330 vertex & fragment shaders, uniform passing | `src/shaders.h` |
| Model / view / projection matrices (GLM) + normal matrix | `drawCube()` |
| Per-fragment Blinn-Phong lighting (directional + ambient + specular) | `shaders.h` fragment shader |
| **Texture mapping** (UV sampling, mipmaps, `GL_REPEAT` tiling, texture generated in code) | `createCheckerTexture()` + `uUseTexture` branch |
| **Shadow mapping** (2048² depth FBO, orthographic light camera, 3×3 PCF) | FBO setup in `main()` + Pass 1 of the render loop |
| **Multi-pass rendering** (shadow pass → forward pass → HUD pass) | render section of the main loop |
| Depth testing + back-face culling (uses `GL_FRONT` in the shadow pass to reduce acne) | `main()` init / Pass 1 |
| Procedural grid floor (`fwidth` screen-space derivatives for constant-width lines) | `shaders.h`, `uGridScale` branch |
| Distance fog | end of the fragment shader |
| Orthographic HUD (3×5 pixel font built out of cubes) | `main.cpp` — `drawText()` / HUD pass |
| Frame-rate independent movement and camera follow (delta time + exponential smoothing) | update / camera section of the main loop |
| Wireframe mode (`glPolygonMode`) | render section of the main loop |
| **Sound effects** (WAV synthesised in code + Windows `PlaySound`: pickup / hit / game over / restart) | `buildToneWav()` / `playSound()` |

**Design note:** the whole scene — floor, arena walls, player, collectibles, enemies and even the
HUD characters — reuses **one single unit-cube mesh**; only the model matrix (translate / rotate /
scale) changes. That keeps a single VBO/EBO alive for the whole frame and makes the render code
compact and easy to follow.

## 4. Project layout

```
CubeCollector3D/
├─ CubeCollector.exe      compiled game (double-click to run)
├─ run.bat                launcher
├─ build.bat              one-click rebuild
├─ CMakeLists.txt         for CMake / IDE builds
├─ README.md              this file (English)
├─ README.zh-CN.md        Chinese README
├─ REPORT_EN.md           full semester project report (English)
├─ screenshot.png         in-game screenshot
├─ src/
│   ├─ main.cpp           game logic + render pipeline + sound (~940 lines)
│   └─ shaders.h          vertex / fragment / depth shader sources (GLSL 330)
└─ third_party/
    ├─ glad/              OpenGL function loader (glad.c + glad.h)
    ├─ glfw/              GLFW 3.4 (headers + lib-mingw-w64)
    └─ glm/               GLM 1.0.1 math library (headers only)
```

> Not in the repository: `_tools/w64devkit` (the 717 MB portable compiler) and `backup_v1/`
> (a local backup) are excluded via `.gitignore` — see section 5.

## 5. Building

Double-click `build.bat` (or run it from a terminal in the project directory):

```
build.bat
```

It calls `_tools\w64devkit\bin\g++.exe`; the equivalent compiler invocation is:

```
g++ -std=c++17 -O2 -Isrc -Ithird_party/glad/include -Ithird_party/glfw/include -Ithird_party/glm ^
    src/main.cpp third_party/glad/src/glad.c ^
    -Lthird_party/glfw/lib-mingw-w64 -lglfw3 -lopengl32 -lgdi32 -lwinmm ^
    -static -static-libgcc -static-libstdc++ -o CubeCollector.exe
```

**Building from a fresh clone.** The repository does **not** contain `_tools/w64devkit` (the
portable MinGW toolchain, 717 MB), so `build.bat` will not work as-is on a clean checkout. Two ways
around it:

1. Install MinGW-w64 (or MSYS2's `g++`) and put it on `PATH`, then comment out the
   `set PATH=%~dp0_tools\w64devkit\bin;%PATH%` line in `build.bat` and run it; or
2. Download [w64devkit](https://github.com/skeeto/w64devkit/releases), extract it to
   `_tools\w64devkit`, and `build.bat` works unchanged.

If you only want to play, just run `CubeCollector.exe` — no build step required.

**Visual Studio users:** you can open `CMakeLists.txt` directly. Note that the bundled GLFW library
in `third_party/glfw/lib-mingw-w64` is a MinGW build; for MSVC you need the `lib-vc2022` variant
from `glfw-3.4.bin.WIN64.zip`.

## 6. Possible extensions

- Bitmap-font texture (or FreeType) for nicer text rendering
- Multiple lights, normal mapping, cascaded shadow maps
- Level / time-attack modes, background music (sound is currently a single `PlaySound` channel —
  a mixer such as miniaudio would allow overlapping tracks)
- Load OBJ models instead of cubes (a small OBJ parser is enough)
- Split into `Renderer` / `Game` / `Input` classes for a cleaner architecture