# Navit Pocket

Navit Pocket is an offline GPS navigator for Palm OS 5, Windows Mobile and Pocket PC. Search for addresses and nearby places, plan trips on foot, by bike or by car and follow directions on the map. Windows Mobile also has spoken directions.

<img src="docs/navit-pocket-route.png" alt="Night driving near Calgary Airport with the next turn and distance left" width="200">

[Quick start](#quick-start) · [Supported devices](#supported-devices) · [Guides](#guides) · [Screenshots](#screenshots) · [Build from source](#build-from-source)

## Quick start

### Palm OS 5

1. Download [Navit.prc](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.prc) and a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest).
2. Copy `Navit.prc` to `PALM/Launcher` on the SD card. Extract the ZIP and drag its `maps` folder into `navit` at the root of the card. Create the folders if needed.
3. Choose the card in Applications, open **Navit** and [plan a trip or connect a Bluetooth GPS](docs/palm.md).

### Windows Mobile and Pocket PC

1. Download [Map Builder for Windows or Linux](https://github.com/roge-rm/navit-pocket/releases/latest). Extract it and [open Map Builder](#open-map-builder).
2. Under **Install or update**, choose a region. The list shows the map date, download size and space needed on the handheld.
3. Choose your card or a folder on your computer and click **Install**. If you chose a folder, drag the new `navit` folder to the card or internal storage.
4. On the handheld, open `navit/navit.exe` and [set up GPS](docs/navigation.md#set-up-gps). To quit, tap the three lines at the bottom right, then the power symbol at the top right.

## Supported devices

| What you need | Requirements |
|---|---|
| Palm OS 5 | ARM handheld with a colour touchscreen, SD card and optional Bluetooth NMEA receiver |
| Windows Mobile or Pocket PC 2003 | ARM touchscreen handheld, internal storage or SD card and optional built-in or Bluetooth NMEA receiver on a COM port |
| Map Builder | Windows x64, Ubuntu 24.04 x64 or Debian 13 amd64 |

In Frond, the Palm T\|X ran a route with Bluetooth GPS. The Treo 650 GSM and Zire 72 opened the map and menus from a FAT16 card. I haven’t tested on Palm hardware.

Windows Mobile tests in Frond used the HP iPAQ h4350 (Pocket PC 2003), rx5915 (Windows Mobile 5) and 210 (Windows Mobile 6). Earlier versions have also been used on a physical Windows Mobile 5 handheld.

## Open Map Builder

The desktop packages include Java, the map converter, Navit for Windows Mobile and the map updater. You choose which maps to download.

| Computer | Open after extracting |
|---|---|
| Windows | `Navit Pocket Map Builder.exe` in the extracted folder |
| Linux | `bin/Navit Pocket Map Builder` in the extracted `.tar.gz` folder |

On Windows, save card images on an NTFS drive. The Linux package is built on Ubuntu 24.04 and tested on Debian 13.

## Guides

| I want to | Open |
|---|---|
| Install, search and navigate on Palm OS | [Use Navit on Palm OS](docs/palm.md) |
| Install on a Windows Mobile handheld, add a Today shortcut or update the app | [Install or update Navit](docs/install.md) |
| Make a custom map or keep several regions on one card | [Make and update maps](docs/maps.md) |
| Connect a built-in or Bluetooth receiver | [Set up GPS](docs/navigation.md#set-up-gps) |
| Pan the map, remove a point or repeat a search | [Use the map](docs/navigation.md#use-the-map) |
| Add, move or remove stops and clear a route | [Plan a trip](docs/navigation.md#plan-a-trip) |
| Walk, cycle or record a GPS track | [Travel modes](docs/navigation.md#travel-modes) |

## Screenshots

[Watch the 24-second demo](docs/navit-pocket-demo.gif)

| Travel modes | Walking across the Bow River | Cycling the same route |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-travel.png" alt="Travel menu with three modes, route, compass and tracks" width="160"> | <img src="docs/navit-pocket-walkzoom.png" alt="Walking route with footpaths in green" width="160"> | <img src="docs/navit-pocket-cycletrip.png" alt="Cycling guidance with distance and speed" width="160"> |

<img src="docs/navit-pocket-compass.png" alt="Compass pointing to a waypoint 37 metres away" width="200">

### Windows Mobile 5 · 240 × 320

| Main menu | Town search | Nearby |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-menu.png" alt="Main menu and four shortcuts" width="160"> | <img src="docs/navit-pocket-search.png" alt="Town search with Calgary in the results" width="160"> | <img src="docs/navit-pocket-nearby.png" alt="Nearby categories from fuel to services" width="160"> |

| Browse the map | Route options | Stops in order |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-pan.png" alt="Follow GPS after dragging the map" width="160"> | <img src="docs/navit-pocket-route-menu.png" alt="Route controls including Stops and Clear route" width="160"> | <img src="docs/navit-pocket-stops.png" alt="Two stops before Edmonton Airport" width="160"> |

| Move a stop | Day map | Landscape guidance |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-move.png" alt="Move the first stop later or remove it" width="160"> | <img src="docs/navit-pocket-day.png" alt="Airport roads in daylight colours" width="160"> | <img src="docs/navit-pocket-landscape.png" alt="Keep right in 1.6 km with 13 km remaining" width="240"> |

### Windows Mobile 6 · 480 × 640

| Main menu in French | GPS status | Town search |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-fr-menu.png" alt="Main menu in French" width="160"> | <img src="docs/navit-pocket-fr-status.png" alt="GPS status in French while waiting for a receiver" width="160"> | <img src="docs/navit-pocket-fr-search.png" alt="Completing Calgary in the French town search" width="160"> |

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

## Build from source

See the [build guide](docs/build.md) for the Palm OS and Windows Mobile toolchains, the installer and the Java and Python map builders.

## Licence and credits

For help or to report a problem, join [my Discord](https://discord.gg/9Wun47jGC6) and post in **#navit-pocket**.

Navit Pocket is maintained by rm. See [the upstream Navit README](README.upstream.md), [COPYING](COPYING), [GPL-2](GPL-2) and [LGPL-2](LGPL-2).

Maps made from Geofabrik extracts use OpenStreetMap data under the Open Database License 1.0. The map manifest records the source snapshot and conversion settings. [OpenStreetMap copyright](https://www.openstreetmap.org/copyright) · [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/)
