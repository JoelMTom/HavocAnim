# HavocAnim

HavocAnim is a lightweight, Manim-inspired SVG animation renderer written in C++. It progressively reveals SVG outlines, transitions to the original artwork, and encodes the rendered frames into an H.264 MP4 video.

## Features

- Progressive SVG outline animation with smooth easing
- SVG rendering using librsvg and Cairo
- SVG parsing and manipulation using libxml2
- PNG frame generation and MP4 video encoding using FFmpeg
- CMake-based Debug and Release builds

## Prerequisites

- CMake 3.20 or later (recommended for C++23 support)
- A C++23-compatible compiler (GCC or Clang)
- Git, Make (or Ninja), and pkg-config
- libxml2, Cairo, librsvg and FFmpeg development libraries
- FFmpeg built with the `libx264` encoder enabled

### Arch Linux

```bash
sudo pacman -S --needed base-devel git cmake pkgconf libxml2 cairo librsvg ffmpeg
```

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install build-essential git cmake pkg-config \
    libxml2-dev libcairo2-dev librsvg2-dev ffmpeg \
    libavcodec-dev libavformat-dev libavutil-dev \
    libswscale-dev libswresample-dev libavfilter-dev libavdevice-dev
```

Use a distribution release with a sufficiently recent compiler and CMake.

Verify H.264 encoder support:

```bash
ffmpeg -hide_banner -encoders | grep libx264
```

## Build Instructions

### 1. Clone the repository

```bash
git clone https://github.com/JoelMTom/HavocAnim.git
cd HavocAnim
```

### 2. Configure and build

**Debug build** (debug symbols, no optimization):

```bash
cmake -S . -B build/Debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build/Debug --parallel
```

**Release build** (optimized):

```bash
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release --parallel
```

The executables are generated at:

```text
build/Debug/bin/HavocAnim
build/Release/bin/HavocAnim
```

## Running HavocAnim

Use the CMake `run` target to build and execute the program from the repository root:

```bash
cmake --build build/Debug --target run
```

For the Release build:

```bash
cmake --build build/Release --target run
```

Alternatively, run the executable directly from the repository root:

```bash
./build/Release/bin/HavocAnim
```

## Input and Output

The current implementation reads `img1.svg` from the repository root, renders 120 PNG frames at 1280 × 720, and encodes them at 30 FPS into a four-second MP4 video.

```text
HavocAnim/
├── img1.svg
├── frames/
│   ├── frames00000.png
│   ├── ...
│   └── frames00119.png
└── output.mp4
```

To animate a different SVG, replace `img1.svg` or edit the input filename in `main()` in `HavocAnim.cpp` and rebuild. Resolution, frame rate and frame count are configured in the source file. Command-line input arguments are not currently implemented.

The encoder reads supported images from `frames/` in filename order. Use a clean frame directory to avoid including images left by previous runs.

## Clean Build

```bash
cmake --build build/Debug --target clean
```

To clean and rebuild:

```bash
cmake --build build/Debug --clean-first --parallel
```

## Editor Integration

CMake automatically generates `compile_commands.json` in each build directory. To use the Debug configuration with clangd, run from the repository root:

```bash
ln -sfn build/Debug/compile_commands.json compile_commands.json
```

## License

Distributed under the [MIT License](LICENSE).
