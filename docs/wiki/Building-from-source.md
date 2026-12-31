NordCAM is written in C++23 with Qt and Open CASCADE. You need CMake, Ninja, a C++23 compiler, Open CASCADE 7.9, Qt 6.7 or newer, Clipper2, Lua and GoogleTest.

## Linux

```sh
git clone https://github.com/Dandyyo/NordCam.git
cd NordCam
cmake --preset release && cmake --build --preset release
build/release/src/app/nordcam
```

**Without the packages**, let the script set up a build environment in `~/.nordcam-miljo`, and activate it in each new shell before the commands above:

```sh
tools/oppsett.sh
source ~/.nordcam-miljo/aktiver
```

Open CASCADE 8 has removed headers that NordCAM uses, so stay on 7.9.

## Windows

GitHub builds NordCAM on Windows and tests the core there before each release, with conda packages from `tools/miljo.yml`. The steps are in [`bygg.yml`](https://github.com/Dandyyo/NordCam/blob/main/.github/workflows/bygg.yml). There is also a vcpkg preset, `--preset windows`, but it is untested.

## Tests

```sh
ctest --test-dir build/release -j8      # everything
tools/vindustest.sh                     # the window tests, on hidden screens
tools/vindustest.sh -t light toolDialog # one test, in the light theme
```

The window tests need `xvfb-run` and `import` (ImageMagick). Their pictures end up in `build/bilder`. `--preset sanitize` builds the core with ASan and UBSan.

## Where things are

| Folder | Contents |
|---|---|
| `src/core` | Geometry, tools, toolpaths, simulation and post. No Qt and no Open CASCADE. |
| `src/cad` | Models, STEP and STL, 3D meshes |
| `src/app` | The window |
| `posts`, `mdd`, `jaws` | Post processors, machine definitions and example jaws |
| `i18n` | The Norwegian translation. English is in the code. |
| `docs` | User guide, post reference, interface guide and revision history |
