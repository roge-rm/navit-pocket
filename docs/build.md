# Build Navit Pocket

[Back to the README](../README.md)

## Java Map Builder

Build with JDK 21. Extract the Windows Mobile runtime ZIP into `build/java-kit`. Add a `tools` folder containing the native `maptool`, `mformat` and `mcopy` for your computer, with any libraries they need. Use the `.exe` tools on Windows. Keep `navit-update.exe` beside the extracted `navit` folder. The packaging script converts this folder to Map Builder’s runtime layout.

Run this from the source directory to build an app with its own Java runtime.

```sh
bash pocket/java/package.sh build/java-kit build/java-app v0.14.0
```

Open the app inside `build/java-app`. The **Navit Pocket Java Map Builder** workflow builds app bundles for Linux x64, Windows x64 and Apple silicon. It builds Monaco, checks the exported card images and uploads the bundles that pass.

## Windows Mobile runtime

Install CMake, make, xsltproc, ksvgtopng, GNU gettext and the ARM Windows CE CeGCC toolchain. The build uses `/opt/mingw32ce` by default. Set `MINGW32CE_PATH` if the toolchain is installed elsewhere.

```sh
bash pocket/build.sh
QT_QPA_PLATFORM=offscreen cmake --build build/ce --target navit_config_xml images locales -j4
python3 pocket/stage_runtime.py build/ce build/pocket-runtime
```

In the Python Map Builder, choose `build/pocket-runtime` as **Pocket runtime** when exporting an install. The updater is at `build/ce/navit-update.exe`. Pass `--language fr` to `stage_runtime.py` to start in French or `--gps-port` followed by a port number for a different GPS COM port.

To make the portable ZIP and the standalone handheld installer, run these commands after staging the runtime.

```sh
python3 pocket/package_runtime.py build/pocket-runtime build/ce/navit-update.exe build/navit-pocket-0.14.0-runtime.zip
sh pocket/build_setup.sh build/navit-pocket-0.14.0-runtime.zip build/Navit-Pocket-0.14.0-Setup.exe
```

## Python Map Builder

Install CMake, Ninja, a C compiler, pkg-config, GLib, zlib and protobuf-c development files, protoc-c, Python with Tk, and mtools. Build maptool and open Map Builder from the source directory.

```sh
cmake -S . -B build/host -G Ninja -DSAMPLE_MAP=OFF \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build/host --target maptool -j4
python3 pocket/map_builder.py --maptool build/host/navit/maptool/maptool
```
