# Cube Collector 3D — 现代 OpenGL 小游戏

[English](README.md) | **中文**

一个用 **现代 OpenGL（3.3 Core Profile）** 写的简易 3D 小游戏，对应《Computer Graphics Programming》
课程学期项目要求：可运行的小游戏 + 必须使用 modern OpenGL。

- 语言 / 平台：C++17 / Windows
- 图形 API：OpenGL 3.3 Core（GLSL 330，无固定管线）
- 依赖：GLFW 3.4、GLAD（GL 3.3 core 加载器）、GLM（数学库），全部已放在 `third_party/`
- 成品：`CubeCollector.exe`（静态链接，1MB 左右，双击即可运行，不需要额外 DLL）

![screenshot](screenshot.png)

---

## 1. 怎么运行

**方式一（最简单）**：双击 `CubeCollector.exe`

**方式二**：双击 `run.bat`

> 需要显卡驱动支持 OpenGL 3.3 及以上（2010 年之后的独显/核显基本都支持）。
> 如果你的机器是核显 + 双显卡笔记本，程序默认会用高性能 GPU 或核显，二者都能跑。

## 2. 玩法

| 按键 | 功能 |
|------|------|
| `W` `A` `S` `D` | 移动蓝色方块 |
| `F1` | 切换线框模式（演示用，能清楚看到三角面） |
| `M` | 静音 / 取消静音 |
| `R` | 游戏结束后重新开始 |
| `ESC` | 退出 |

规则：

- 吃掉**金色发光方块** +10 分
- 被**红色方块**撞到扣 1 条命（共 3 条命，被撞后有 1.5 秒无敌闪烁）
- 分数越高，红色方块追得越快
- 生命耗尽 → GAME OVER，按 `R` 重开
- 左上角是分数，右上角的蓝色小方块是剩余生命

## 3. 用到的现代 OpenGL 技术点（写报告可以直接对照）

| 技术点 | 代码位置 |
|--------|----------|
| OpenGL 3.3 Core Context（`glfwWindowHint`） | `main.cpp` — `main()` 开头 |
| VAO / VBO / EBO 顶点数据管理 | `main.cpp` — `buildUnitCube()` + 上传段 |
| 顶点属性指针（位置/法线/UV 三个属性） | 同上 |
| GLSL 330 顶点/片元着色器、uniform 传参 | `src/shaders.h` |
| 模型/视图/投影矩阵（GLM），法线矩阵 | `drawCube()` |
| 逐片元 Blinn-Phong 光照（方向光 + 环境光 + 高光） | `shaders.h` 片元着色器 |
| **纹理映射**（UV 采样 + mipmap + REPEAT 平铺，贴图用代码生成） | `createCheckerTexture()` + 片元着色器 `uUseTexture` |
| **阴影贴图 Shadow Mapping**（深度 FBO 2048² + 正交光相机 + 3x3 PCF） | `main()` 里 FBO 创建 + 主循环 Pass 1 |
| **多 Pass 渲染**（阴影 Pass → 前向着色 Pass → HUD Pass） | 主循环 render 段 |
| 深度测试 + 背面剔除（阴影 Pass 里用 `GL_FRONT` 减少阴影痤疮） | `main()` 初始化 / Pass 1 |
| 程序化网格地面（`fwidth` 屏幕空间导数做抗锯齿网格线） | `shaders.h` 片元着色器 `uGridScale` 分支 |
| 距离雾（fog） | 片元着色器结尾 |
| 正交投影画 HUD（3x5 像素字模 + 立方体拼字） | `main.cpp` — `drawText()` / HUD pass |
| 帧率无关的移动与相机跟随（delta time + 指数平滑） | 主循环 update / camera 段 |
| 线框模式（`glPolygonMode`） | 主循环 render 段 |
| **音效**（代码内合成 WAV + Windows `PlaySound`，含拾取/受伤/结束/重开） | `buildToneWav()` / `playSound()` |

**设计要点**：整个场景（地面、围墙、玩家、收集物、敌人、HUD 字符）复用**同一个单位立方体网格**，
只改变模型矩阵的平移/旋转/缩放，所以只需要一份 VBO/EBO，渲染调用集中、结构清晰。

## 4. 目录结构

```
CubeCollector3D/
├─ CubeCollector.exe      ← 编译好的游戏（双击运行）
├─ run.bat                ← 启动脚本
├─ build.bat              ← 一键重新编译
├─ CMakeLists.txt         ← 想用 CMake/IDE 打开时使用
├─ README.md              ← 英文说明
├─ README.zh-CN.md        ← 本文件（中文说明）
├─ REPORT_EN.md           ← 英文项目报告（可直接交/改一改再交）
├─ screenshot.png         ← 运行截图
├─ src/
│   ├─ main.cpp           ← 游戏逻辑 + 渲染管线 + 音效（约 940 行）
│   └─ shaders.h          ← 顶点/片元/深度着色器源码（GLSL 330）
└─ third_party/
    ├─ glad/              ← OpenGL 函数加载器（glad.c + glad.h）
    ├─ glfw/              ← GLFW 3.4（include + lib-mingw-w64）
    └─ glm/               ← GLM 1.0.1 数学库（header-only）
```

> 仓库里**不包含** `_tools/w64devkit`（717 MB 便携编译器）和 `backup_v1`（本地备份），
> 已由 `.gitignore` 排除，详见第 5 节。

## 5. 修改后怎么重新编译

双击 `build.bat`（或在本目录打开终端运行）：

```
build.bat
```

它内部调用 `_tools\w64devkit\bin\g++.exe`，编译命令等价于：

```
g++ -std=c++17 -O2 -Isrc -Ithird_party/glad/include -Ithird_party/glfw/include -Ithird_party/glm ^
    src/main.cpp third_party/glad/src/glad.c ^
    -Lthird_party/glfw/lib-mingw-w64 -lglfw3 -lopengl32 -lgdi32 -lwinmm ^
    -static -static-libgcc -static-libstdc++ -o CubeCollector.exe
```

> 如果你电脑上装了 Visual Studio，也可以直接用 `CMakeLists.txt` 生成工程打开（注意 GLFW 的
> `lib-mingw-w64` 是 MinGW 格式的库，改用 MSVC 时需对应替换成 `third_party/glfw/lib-vc2022`，
> 该目录当前已被清理，重新下载 glfw-3.4.bin.WIN64.zip 即可）。

> **从 GitHub 克隆后编译**：仓库里**不包含** `_tools\w64devkit`（717 MB 的便携编译器）和
> `backup_v1\`（本地备份）。换机器编译需要先装 MinGW-w64（或 MSYS2 的 `g++`），把它加到 PATH 后
> 把 `build.bat` 里那一行 `set PATH=%~dp0_tools\w64devkit\bin;%PATH%` 注释掉，再运行 `build.bat`；
> 或者直接下载 [w64devkit](https://github.com/skeeto/w64devkit/releases) 解压到 `_tools\w64devkit`
> 即可原样使用。只是想玩的话，双击仓库里的 `CubeCollector.exe` 就行，无需编译。

## 6. 想继续扩展的方向（答辩时可以说）

- 加中文/英文文字的 bitmap 字体纹理，或接 FreeType 渲染字体
- 多光源、法线贴图、级联阴影（Cascade Shadow Map）
- 加关卡/计时模式、背景音乐（现在是单音轨音效，可用 miniaudio 换成 mixer）
- 把立方体换成加载的 OBJ 模型（自己写个简单的 OBJ 解析器即可）
- 拆成多文件：`Renderer` / `Game` / `Input` 三个类，便于写进报告