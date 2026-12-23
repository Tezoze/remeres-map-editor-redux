# Building on Arch Linux

## 1. Pattern & Key Files
- `tools/arch/build.sh`: configures and builds into `build-arch/` with Ninja, GCC and ccache.
- `tools/arch/conanfile.txt`: libraries with pinned versions: `sol2` and `cpr` (not packaged by Arch), glad 1 and Lua 5.4 (Arch defaults to glad 2 and Lua 5.5), `nlohmann_json` and Catch2. Everything else comes from pacman: `cmake ninja ccache wxwidgets-gtk3 boost protobuf spdlog fmt glm tomlplusplus libwebp nanosvg`.
- `CMakeLists.txt`: `rme_core` holds every editor source except `application.cpp`. The editor and all full-editor tests link the same objects, so sources are compiled once.

## 2. When to Use It
Do:
- Use the script for every build here; it runs Conan again only when `conanfile.txt` changed.
- Name targets to save time, for example a single test. `JOBS=8` limits the number of compilers.
Don't:
- Don't use the system Lua 5.5: sol2 3.5 refuses it.
- Don't build another type than Release into `build-arch/`: the Conan libraries are Release only.

## 3. Minimal Usage
```bash
tools/arch/build.sh                                   # everything
ctest --test-dir build-arch --output-on-failure       # all tests
tools/arch/build.sh rme && build-arch/rme             # only the editor
```

## 4. Invariants & Pitfalls
- `build-arch/data` is a link to the repository's `data/` (`RME_LINK_DATA`). Tilesets saved in the editor change the repository, and the next build does not overwrite them.
- On Wayland wxGLCanvas uses EGL. `GetCurrentGLContext()` asks EGL first; with GLX alone the editor crashes when it draws a map.
- `build-arch/` can be deleted at any time.
