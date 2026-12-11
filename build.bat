@echo off
REM ---------------------------------------------------------------------------
REM Build script for Cube Collector 3D (MinGW-w64 / w64devkit, no CMake needed)
REM Run this file from anywhere; the exe ends up next to this script.
REM ---------------------------------------------------------------------------
setlocal
cd /d "%~dp0"

set PATH=%~dp0_tools\w64devkit\bin;%PATH%

g++ -std=c++17 -O2 ^
    -Isrc -Ithird_party/glad/include -Ithird_party/glfw/include -Ithird_party/glm ^
    src/main.cpp third_party/glad/src/glad.c ^
    -Lthird_party/glfw/lib-mingw-w64 -lglfw3 -lopengl32 -lgdi32 -lwinmm ^
    -static -static-libgcc -static-libstdc++ ^
    -o CubeCollector.exe

if errorlevel 1 (
    echo.
    echo [BUILD FAILED]
    exit /b 1
)

echo.
echo [BUILD OK]  CubeCollector.exe
