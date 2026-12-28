# BriansiPadOS

A clean-room, open-source C++20 tablet operating system compositor, Stage Manager windowing shell, and Apple Pencil / Stylus ink engine licensed under **GNU AGPL-3.0-or-later**.

## Features (`v0.2.0`)
- **Stage Manager & Multitasking Compositor**: Live Stage Strip, draggable Split View divider, Slide Over floating panel, and Full Screen modes.
- **Stylus & Palm Rejection Engine**: High-frequency pressure/tilt ink strokes with active palm rejection filtering finger touches while drawing.
- **Shared `.bsapp` Plugin Loader**: Dynamic ABI (`bsapp_abi.h`) compatible with `BriansSoftwareiOS` and `BriansiPadOS` apps.
- **Cross-Platform Desktop Tablet Simulator (`briansiPadOS-sim`)**: Built with C++20, SDL2, and Dear ImGui, including `--headless` smoke-test verification.

## Build & Run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/briansiPadOS-sim
```

## License
Licensed under the **GNU Affero General Public License v3.0 or later (AGPL-3.0-or-later)**. See `LICENSE`.
