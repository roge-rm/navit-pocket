# Navit Pocket

Navit Pocket gives the HP iPAQ rx5915 offline maps, address and place search, and spoken driving directions. It uses Navit's routing engine and a touch layout for the iPAQ's 240 × 320 screen.

<img src="docs/navit-pocket-route.png" alt="Turn guidance near Calgary Airport on Navit Pocket" width="200">

Map data © OpenStreetMap contributors. [OpenStreetMap copyright](https://www.openstreetmap.org/copyright)

[Quick start](#quick-start) · [Install Map Builder](#install-map-builder) · [Supported devices](#supported-devices) · [Install on the iPAQ](#install-on-the-ipaq) · [Use Navit](#use-navit) · [Make a map](#make-a-map) · [Update a map](#update-a-map) · [Build from source](#build-from-source)

## Quick start

1. [Install Map Builder](#install-map-builder) on your computer.
2. [Build a map](#make-a-map) for the region you want, then export an [SD install](#run-from-sd) or an [iPAQ File Store install](#copy-to-the-ipaq-file-store).
3. Open `navit.exe` on the iPAQ. Tap **Menu**, then **Search** for an address or **Nearby** for fuel, food and other places.

## Install Map Builder

Both packages include the map converter, Windows Mobile runtime and map updater. Download the package for your computer. [GitHub Releases](https://github.com/roge-rm/navit-pocket/releases)

### Windows

Install Python 3.10 or later from python.org with Tcl/Tk and the Python launcher. Extract the Windows x64 ZIP and open `Start Map Builder.cmd`. Save SD image files on an NTFS drive. [Python for Windows](https://www.python.org/downloads/windows/)

### Debian

Install the package with APT on Debian 13 for 64-bit PCs, then open **Navit Pocket Map Builder** from the applications menu.

```sh
sudo apt install ./navit-pocket-map-builder_0.6.0.rc2-1_amd64.deb
```

The [source build](#desktop-map-builder) is available for other Linux systems.

## Supported devices

| Device or computer | Requirements |
|---|---|
| HP iPAQ rx5915 | Windows Mobile 5, built-in GPS on COM7, portrait or landscape |
| Windows Mobile device with an SD slot | ARM, compatible GPS port and enough space on the card for the install |
| Map Builder computer | Windows x64 with Python and Tk, or Debian 13 amd64 |

The release candidate was checked on the rx5915 in Frond. Testing on the physical iPAQ and other Windows Mobile models is pending.

## Install on the iPAQ

### Run from SD

Choose **Run from SD** when you export the install. Write an exported image to a spare card with an image writer, or copy the contents of a folder export to a card. Writing an image replaces the card's contents.

In File Explorer, open the card, open `navit`, then tap `navit.exe`. The app uses about 2 MiB of temporary space on the device. Its map and saved places stay on the card.

### Copy to the iPAQ File Store

Choose **Copy to internal storage** when you export the install. Put the exported files on a card. On the iPAQ, copy the `navit` folder from the card into the iPAQ File Store. Open the copied folder and tap `navit.exe`. You can eject the card after the copy.

## Use Navit

| Control | What it does |
|---|---|
| **Search** | Find a town, street or house number in the map |
| **Bookmarks** | Open a saved favourite |
| **History** | Reopen a previous destination |
| **Nearby** | Find fuel, charging, food, shops, lodging or services |
| **Route** | View or manage the current route |

Choose **Menu**, **Settings**, **Tools**, **Quit** before changing the map or removing an SD card that Navit is running from.

## Make a map

1. Open Map Builder and choose a Geofabrik region. Click **Check download** to see its date and size. You can also pick a local OpenStreetMap PBF file.
2. Choose **Car**, **Car with more detail** or **Custom**. Car keeps address search and Nearby while saving space. The detailed preset adds buildings, land cover, small waterways, paths and minor service roads.
3. Choose a new output folder and click **Build map**.
4. Click **Export install**. Choose **Run from SD** or **Copy to internal storage**, then choose a folder or FAT16 image. Enter the card capacity and, for the File Store, the free space reported on the device.

## Update a map

Open **Map updates**, then **Refresh saved map**. Select the previous converted map folder. Its manifest supplies the region, profile and detail options. For a local extract, select the new PBF under **Map setup** and build it again.

- **Run from SD.** Quit Navit, mount the card on the computer, then use **Update Run from SD**. Select the new map and the existing navit folder on the card. Update a card from one Map Builder window at a time.
- **iPAQ File Store.** Use **Export update card**. Copy the export onto a spare card or write the update image to that card. Quit Navit and open `navit-update.exe` on the card in File Explorer.

The update keeps favourites, History and settings in place. It retains the previous map while switching files. If a File Store update is interrupted, run the updater again before opening Navit.

## Build from source

### Desktop Map Builder

Install CMake, Ninja, a C compiler, pkg-config, GLib, zlib and protobuf-c development files, protoc-c, Python with Tk, and mtools. Build maptool and open Map Builder from the source directory.

```sh
cmake -S . -B build/host -G Ninja -DSAMPLE_MAP=OFF \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build/host --target maptool -j4
python3 pocket/map_builder.py --maptool build/host/navit/maptool/maptool
```

### Java Map Builder

Build with JDK 21. Extract the Windows Mobile runtime ZIP into a kit folder. Add a `tools` folder containing the native `maptool`, `mformat` and `mcopy` for your computer, with any libraries they need. Use the `.exe` tools on Windows. The kit already has `runtime/` and `navit-update.exe`.

Run this from the source directory to build an app with its own Java runtime.

```sh
bash pocket/java/package.sh build/java-kit build/java-app v0.6.0-rc2
```

Open the app inside `build/java-app`. The **Navit Pocket Java Map Builder** workflow builds app bundles for Linux x64, Windows x64 and Apple silicon. It builds Monaco, checks the exported card images and uploads the bundles that pass.

### Windows Mobile runtime

Install CMake, make, xsltproc, ksvgtopng, GNU gettext and the ARM Windows CE CeGCC toolchain. The build uses `/opt/mingw32ce` by default. Set `MINGW32CE_PATH` if the toolchain is installed elsewhere.

```sh
bash pocket/build.sh
QT_QPA_PLATFORM=offscreen cmake --build build/ce --target navit_config_xml images locales -j4
python3 pocket/stage_runtime.py build/ce build/pocket-runtime
```

In Map Builder, choose `build/pocket-runtime` as **Pocket runtime** when exporting an install. The updater is at `build/ce/navit-update.exe`. Pass `--language fr` to `stage_runtime.py` for French or `--gps-port` followed by a port number for a different GPS COM port.

## Licence and credits

Navit Pocket is maintained by rmrf. See [the upstream Navit README](README.upstream.md), [COPYING](COPYING), [GPL-2](GPL-2) and [LGPL-2](LGPL-2).

Maps made from Geofabrik extracts use OpenStreetMap data under the Open Database License 1.0. The map manifest records the source snapshot and conversion settings. [OpenStreetMap copyright](https://www.openstreetmap.org/copyright) · [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/)
