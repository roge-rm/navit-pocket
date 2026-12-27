# Navit Pocket

Navit Pocket gives the HP iPAQ rx5915 offline maps, address and place search, and spoken driving directions. It uses Navit's routing engine and a touch layout for the iPAQ's 240 × 320 screen.

<img src="docs/navit-pocket-route.png" alt="Turn guidance near Calgary Airport on Navit Pocket" width="200">

Map data © OpenStreetMap contributors. [OpenStreetMap copyright](https://www.openstreetmap.org/copyright)

[Quick start](#quick-start) · [Supported devices](#supported-devices) · [Install on the iPAQ](#install-on-the-ipaq) · [Use Navit](#use-navit) · [Make a map](#make-a-map) · [Update a map](#update-a-map) · [Build from source](#build-from-source)

## Quick start

1. Open [GitHub Releases](https://github.com/roge-rm/navit-pocket/releases) and choose the Alberta Car download for [SD](#run-from-sd) or the [iPAQ File Store](#copy-to-the-ipaq-file-store).
2. Put the files on the device and open `navit.exe` in File Explorer.
3. Tap **Menu**, then **Search** for an address or **Nearby** for fuel, food and other places.

## Supported devices

| Device or computer | Requirements |
|---|---|
| HP iPAQ rx5915 | Windows Mobile 5, built-in GPS on COM7, portrait or landscape |
| Windows Mobile device with an SD slot | ARM, compatible GPS port and enough space on the card for the install |
| Map Builder computer | Linux, Python 3.10 or newer with Tk, mtools and Navit Pocket's host maptool |

The release candidate was checked on the rx5915 in Frond. Testing on the physical iPAQ and other Windows Mobile models is pending.

## Install on the iPAQ

### Run from SD

Download the Alberta SD image ZIP. Unpack the image and write it to a spare SD card with an image writer. Writing the image replaces the card's contents.

In File Explorer, open the card, open `navit`, then tap `navit.exe`. The app uses about 2 MiB of temporary space on the device. Its map and saved places stay on the card.

### Copy to the iPAQ File Store

Download the Alberta File Store ZIP. Unpack it and copy its contents to an SD card. On the iPAQ, copy the `navit` folder from the card into the iPAQ File Store. Open the copied folder and tap `navit.exe`. You can eject the card after the copy.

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

Download the Pocket runtime ZIP and extract it. Use the matching source download to [build the host maptool](#desktop-map-builder).

1. Open Map Builder and choose a Geofabrik region. Click **Check download** to see its date and size. You can also pick a local OpenStreetMap PBF file.
2. Choose **Car**, **Car with more detail** or **Custom**. Car keeps address search and Nearby while saving space. The detailed preset adds buildings, land cover, small waterways, paths and minor service roads.
3. Choose a new output folder and click **Build map**.
4. Click **Export install**. Select the extracted runtime folder and the converted map folder. Choose **Run from SD** or **Copy to internal storage**, then choose a folder or FAT16 image. Enter the card capacity and, for the File Store, the free space reported on the device.

## Update a map

Open **Map updates**, then **Refresh saved map**. Select the previous converted map folder. Its manifest supplies the region, profile and detail options. For a local extract, select the new PBF under **Map setup** and build it again.

- **Run from SD.** Quit Navit, mount the card on the computer, then use **Update Run from SD**. Select the new map and the existing navit folder on the card.
- **iPAQ File Store.** Use **Export update card** and select `navit-update.exe` from the runtime ZIP. Copy the export onto a spare card or write the update image to that card. Quit Navit and open `navit-update.exe` on the card in File Explorer.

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

### Windows Mobile runtime

Install CMake, make, xsltproc, ksvgtopng, GNU gettext and the ARM Windows CE CeGCC toolchain. The build uses `/opt/mingw32ce` by default. Set `MINGW32CE_PATH` if the toolchain is installed elsewhere.

```sh
bash pocket/build.sh
QT_QPA_PLATFORM=offscreen cmake --build build/ce --target navit_config_xml images locales -j4
python3 pocket/stage_runtime.py build/ce build/pocket-runtime
```

The updater is at `build/ce/navit-update.exe`. Pass `--language fr` to `stage_runtime.py` for French or `--gps-port` followed by a port number for a different GPS COM port.

## Licence and credits

Navit Pocket is maintained by rmrf. See [the upstream Navit README](README.upstream.md), [COPYING](COPYING), [GPL-2](GPL-2) and [LGPL-2](LGPL-2).

The Alberta starter map uses OpenStreetMap data supplied by Geofabrik under the Open Database License 1.0. The map manifest records the source snapshot and conversion settings. [OpenStreetMap copyright](https://www.openstreetmap.org/copyright) · [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/)
