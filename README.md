# Navit Pocket

Navit Pocket is an offline GPS navigator for Windows Mobile and Pocket PC. You can search for addresses and nearby places, get spoken directions and run it straight from an SD card.

<img src="docs/navit-pocket-route.png" alt="Night driving near Calgary Airport on a VGA screen, keeping right in 1.5 km" width="200">

[Quick start](#quick-start) · [Supported devices](#supported-devices) · [Make a map](#make-a-map) · [Install Navit](#install-navit) · [Set up GPS](#set-up-gps) · [Plan a drive](#plan-a-drive) · [Update a map](#update-a-map) · [Screenshots](#screenshots) · [Build from source](#build-from-source)

## Quick start

1. Get **Navit Pocket Map Builder** for Windows or Linux from [GitHub Releases](https://github.com/roge-rm/navit-pocket/releases). Extract the archive and [open Map Builder](#open-map-builder).
2. [Make a map](#make-a-map) for your area. Start with **Car**.
3. [Export the install](#install-navit) to an SD card. [Check the GPS port](#set-up-gps).
4. On the handheld, open `navit.exe` in File Explorer. Tap **Menu**, then **Search** to [choose a destination](#plan-a-drive).

## Supported devices

Navit Pocket is intended for any ARM device running Windows Mobile or Pocket PC 2003 with a touchscreen and a compatible GPS receiver.

| What you need | Requirements |
|---|---|
| Handheld | Space on an SD card or in internal storage for Navit and your map |
| GPS | Built-in or Bluetooth receiver that sends NMEA over a COM port |
| Map Builder | Windows x64, Ubuntu 24.04 x64 or Debian 13 amd64 |

Tested in Frond on the HP iPAQ h4350 (Pocket PC 2003), rx5915 (Windows Mobile 5) and 210 (Windows Mobile 6). Physical devices and other models are untested.

## Open Map Builder

The desktop packages include Java, the map converter, Navit for Windows Mobile and the map updater. You choose which maps to download.

| Computer | Open after extracting |
|---|---|
| Windows | `Navit Pocket Map Builder.exe` in the extracted folder |
| Linux | `bin/Navit Pocket Map Builder` in the extracted `.tar.gz` folder |

On Windows, save card images on an NTFS drive. The Linux package is built on Ubuntu 24.04 and tested on Debian 13.

## Make a map

1. Under **Build map**, search for a **Geofabrik region**. Select it and click **Check download** for the date and download size. If you already have an OpenStreetMap extract, choose **Local PBF file** and enter its source date.
2. Choose a **Map profile**. If you need a **Default country**, use a two-letter code such as `CA` or `NO`.
3. Pick a **New map folder** and click **Build map**. Keep this folder for [updates](#update-a-map).

| Profile | What goes on the map |
|---|---|
| **Car** | Roads, address search and places for **Nearby** |
| **Car with more detail** | Adds buildings, land cover, small waterways, paths and minor service roads |
| **Custom** | Choose each of those details separately and whether to keep points of interest |

## Install Navit

In **Export install**, select the map folder and choose where Navit will run.

| Install mode | What to do on the handheld |
|---|---|
| **Run from SD** | Open `navit/navit.exe` on the card. Leave about 2 MiB free on the handheld for temporary files. Bookmarks and History stay on the card. |
| **Copy to internal storage** | Copy the whole `navit` folder to internal storage. Open `navit.exe` there. You can remove the card after copying. |

1. Enter **Card capacity (MiB)**. For an internal install, also enter **Free space on device (MiB)**.
2. Choose an **Export format** and a new output location, then click **Export install**.
3. For **Copyable folder**, copy the contents to the root of the card. For **SD card image**, write the FAT16 image to a spare card with an image writer. Writing an image erases the card.

Keep your existing installation if you already use Navit. See [Update a map](#update-a-map) before replacing any files.

## Set up GPS

Navit opens `COM7` by default. If your built-in receiver uses that port, you’re ready to go.

1. For a built-in receiver, look up the GPS port for your device. For a Bluetooth receiver, pair it with the handheld and set up an outgoing connection using the Serial Port Profile (SPP). Note the outgoing COM port.
2. In Navit, tap **Menu**, **Settings**, then **GPS port**.
3. Use the arrows to choose the port and tap **Save**. Quit Navit and reopen it to use the new port. If the Bluetooth browser opens, choose the receiver.

## Plan a drive

Tap **Menu**, then **Search**. Choose the country if asked, enter a town and pick a street or house number. Tap **Set as destination**. The top of the map shows the next turn and the distance to it. The bottom shows the distance left and your estimated arrival time.

| Control | What it does |
|---|---|
| **+** and **−** | Zoom in and out |
| Arrow after panning | Return to your GPS position |
| **Bookmarks** | Open a saved place |
| **History** | Reopen a previous destination |
| **Nearby** | Find fuel, charging, food, shops, lodging or services |
| **Route** | View or change the current route |

To quit, tap **Menu**, **Settings**, **Tools**, then **Quit**. Do this before removing a card Navit is running from or changing the map.

## Update a map

Quit Navit before updating. Both methods keep bookmarks, History and settings. Leave room for the previous map while the files are switched.

In **Map updates**, choose **Refresh saved map** and select the map folder you kept. Map Builder reads the region, profile and detail options from `manifest.json`. For a local extract, use **Build map** with the new PBF file.

### Run from SD

Put the card in your computer. Choose **Update Run from SD**, then select the new map folder and the existing `navit` folder on the card. Use one Map Builder window at a time for that card.

### Internal storage

The updater on the handheld only works with `\iPAQ File Store\navit`. If your device uses a different path, use **Run from SD** for updates through Map Builder.

To update that folder, choose **Export update card**. Copy the exported files to a spare card or write the update image to it. Open `navit-update.exe` on the card. If the update is interrupted, run the updater again before opening Navit.

## Screenshots

### Windows Mobile 5 · 240 × 320

| Main menu | Town search | Nearby |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-menu.png" alt="Six main menu buttons" width="160"> | <img src="docs/navit-pocket-search.png" alt="Town search with Calgary in the results" width="160"> | <img src="docs/navit-pocket-nearby.png" alt="Nearby categories from fuel to services" width="160"> |

| Daytime guidance | The same drive in landscape |
|:---:|:---:|
| <img src="docs/navit-pocket-day.png" alt="Route leaving Calgary Airport in portrait" width="200"> | <img src="docs/navit-pocket-landscape.png" alt="Keep right in 1.2 km with 13 km remaining" width="200"> |

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

## Build from source

### Java Map Builder

Build with JDK 21. Extract the Windows Mobile runtime ZIP into `build/java-kit`. Add a `tools` folder containing the native `maptool`, `mformat` and `mcopy` for your computer, with any libraries they need. Use the `.exe` tools on Windows. The kit already has `runtime/` and `navit-update.exe`.

Run this from the source directory to build an app with its own Java runtime.

```sh
bash pocket/java/package.sh build/java-kit build/java-app v0.6.0
```

Open the app inside `build/java-app`. The **Navit Pocket Java Map Builder** workflow builds app bundles for Linux x64, Windows x64 and Apple silicon. It builds Monaco, checks the exported card images and uploads the bundles that pass.

### Windows Mobile runtime

Install CMake, make, xsltproc, ksvgtopng, GNU gettext and the ARM Windows CE CeGCC toolchain. The build uses `/opt/mingw32ce` by default. Set `MINGW32CE_PATH` if the toolchain is installed elsewhere.

```sh
bash pocket/build.sh
QT_QPA_PLATFORM=offscreen cmake --build build/ce --target navit_config_xml images locales -j4
python3 pocket/stage_runtime.py build/ce build/pocket-runtime
```

In the Python Map Builder, choose `build/pocket-runtime` as **Pocket runtime** when exporting an install. The updater is at `build/ce/navit-update.exe`. Pass `--language fr` to `stage_runtime.py` for French or `--gps-port` followed by a port number for a different GPS COM port.

### Python Map Builder

Install CMake, Ninja, a C compiler, pkg-config, GLib, zlib and protobuf-c development files, protoc-c, Python with Tk, and mtools. Build maptool and open Map Builder from the source directory.

```sh
cmake -S . -B build/host -G Ninja -DSAMPLE_MAP=OFF \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_POLICY_VERSION_MINIMUM=3.5
cmake --build build/host --target maptool -j4
python3 pocket/map_builder.py --maptool build/host/navit/maptool/maptool
```

## Licence and credits

Navit Pocket is maintained by Dan. See [the upstream Navit README](README.upstream.md), [COPYING](COPYING), [GPL-2](GPL-2) and [LGPL-2](LGPL-2).

Maps made from Geofabrik extracts use OpenStreetMap data under the Open Database License 1.0. The map manifest records the source snapshot and conversion settings. [OpenStreetMap copyright](https://www.openstreetmap.org/copyright) · [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/)
