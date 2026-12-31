# BriansiPadOS

A clean-room, open-source tablet shell in C++20, licensed under **GNU AGPL-3.0-or-later**. It runs in a window on macOS and Linux: a home screen, a dock, split-screen multitasking, pen input, ten working apps and a plugin system.

![Split View with a spreadsheet and pen notes](docs/split-view.png)

## Build and run

```bash
# macOS:  brew install sdl2 cmake ninja
# Linux:  sudo apt-get install libsdl2-dev cmake ninja-build
git clone --recurse-submodules https://github.com/bcroner/BriansSoftwareiPadOS.git
cd BriansSoftwareiPadOS
cmake -S . -B build -G Ninja
cmake --build build
./build/briansiPadOS-sim --demo
```

The first configure downloads one pinned revision of Dear ImGui, unless there is a copy in `ThirdParty/imgui`. Without `--demo` the shell starts on the home screen, or with the apps you had open last time. `--help` lists the options.

## Multitasking

- **Full Screen, Split View, Slide Over and floating Stage windows.** The `...` button in a window's title bar picks one. Drag the divider to resize a split.
- **Stage Strip.** Windows that lose their place wait on the left, still open.
- **App switcher, Spotlight and Control Center.** Spotlight finds apps and documents.

| Action | Touch screen | Keyboard (Ctrl or Cmd) |
|---|---|---|
| Home | swipe up from the bottom edge | Shift+H |
| App switcher | swipe up with 3 or more fingers | E |
| Next / previous app | swipe left / right with 3 or more fingers | Tab / Shift+Tab |
| Spotlight | swipe down from the top | K |
| Control Center | swipe down from the top right corner | |
| Undo / redo | tap with 2 / 3 fingers | Z / Shift+Z |
| Split left, split right, full, floating | | arrow keys |
| Close window, rotate, save | | W, R, S |

## Apps

| App | What it does |
|---|---|
| BriansFiles | Folders, rename, duplicate, Trash with restore |
| BriansOfficeSuite | Text documents, and spreadsheets with formulas (CSV) |
| BDECAD Tablet | 2D sketches in millimetres with snapping and measurements; exports DXF |
| BriansNotes | Pressure and tilt ink, marker, eraser, palm rejection; exports SVG |
| BriansTerminal | File, app and network commands inside your documents folder |
| BriansWeb | Reader for plain `http://` pages |
| BriansDB Studio | Runs the [BriansDB](https://github.com/bcroner/BriansDB) SQL engine and keeps its tables |
| BriansGamePlayer | Two games: Bricks and Tiles |
| Settings | Appearance, dock, pen, plugins |
| Calculator | A `.bsapp` plugin, and the example to copy |

Documents save themselves. They are ordinary files; Settings shows the folder.

## Plugins

A `.bsapp` is a shared library that exports the C functions in [`include/bsapp_abi.h`](include/bsapp_abi.h). `plugins/calculator` is a complete example. Put plugins in the `Applications` folder of the data folder, then choose **Look for new plugins** in Settings.

`.bsapp` folders built for **BriansSoftwareiOS** also load. They draw with Dear ImGui directly, so they must be built against the same ImGui revision, which `CMakeLists.txt` pins.

A plugin is native code with full access to your computer. Add only ones you trust.

## Networking

The Web and Terminal apps use the shared [BriansSoftwareNet](https://github.com/bcroner/BriansSoftwareNet) stack. `UserNat` gives it a virtual network card, answers its DHCP and DNS, and carries its TCP over an ordinary socket, so it needs no special permissions.

## Limits

- This is a shell that runs on macOS or Linux. There is no kernel or bootable image here.
- BriansSoftwareNet has no TLS, so `https://` sites do not open.
- SDL2 reports a pen as a mouse, without pressure or tilt. Notes has sliders to set them; a touch screen's own pressure is used when it reports one.
- Spreadsheets are 26 columns by 200 rows. A larger file is refused rather than cut.

## Tests

```bash
ctest --test-dir build --output-on-failure
```

`core` covers the logic, `net` runs the real network stack against a local server, `ui` taps, drags and types its way through the shell, and `headless` draws the demo with no display. Configure with `-DBSIPADOS_SANITIZE=ON` to check memory use as well.

## License

GNU Affero General Public License v3.0 or later. See [LICENSE](LICENSE). Dear ImGui is MIT licensed; the Roboto font is Apache 2.0.
