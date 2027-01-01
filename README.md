# Navit Pocket

Offline GPS navigation for Palm OS 5, Windows Mobile and Pocket PC. An unsigned developer preview is available for Nokia Series 80. Search for an address, find a place nearby or plan a trip by car, by bike or on foot.

<p align="center">
  <img src="docs/navit-pocket-landscape.png" alt="Night driving near Calgary Airport, keeping right in 1.6 km with 13 km remaining" width="320">
</p>

[Download Navit Pocket](https://github.com/roge-rm/navit-pocket/releases/latest) · [Ready-made maps](https://github.com/roge-rm/navit-pocket-maps/releases/latest) · [PDA apps](https://hunke.ws/pda/) · [Discord](https://discord.gg/9Wun47jGC6)

[Quick start](#quick-start) · [Supported devices](#supported-devices) · [Map Builder](#map-builder) · [Controls](#controls) · [Screenshots](#screenshots) · [Build from source](#build-from-source)

## Quick start

All versions use the same maps. If you already have `navit/maps/map.bin` on your SD card, you can keep it.

### Palm OS 5

1. Download [Navit.prc](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.prc) and copy it to `PALM/Launcher` on your SD card.
2. Extract a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest) and drag its `maps` folder into `navit` at the root of the card. Create the folders if needed.
3. In Applications, choose the card and open **Navit**. You can [plan a trip or connect a Bluetooth receiver](docs/palm.md).

### Nokia Series 80

1. Copy [Navit.sis](https://github.com/roge-rm/navit-pocket/releases/download/v0.18.0/Navit.sis) to an MMC. This developer preview is unsigned and uses a test UID.
2. Put the map at `Navit/maps/map.bin` on the card. Open the SIS in **Office** → **File manager** and add Navit Pocket to **Desk**.
3. Press **Esc** on the map for the menu. See the [Series 80 guide](docs/series80.md) for keyboard controls and Bluetooth GPS.

### Windows Mobile and Pocket PC

1. Download [Map Builder for Windows or Linux](https://github.com/roge-rm/navit-pocket/releases/latest), extract it and [open Map Builder](#map-builder).
2. Under **Install or update**, choose a region, select your card or a folder on your computer and click **Install**.
3. If you chose a folder, drag the new `navit` folder to the card or internal storage.
4. Open `navit/navit.exe` on the handheld and [set up GPS](docs/navigation.md#set-up-gps).

Already have a map? Use the [handheld installer](docs/install.md#install-on-the-handheld) to install or update the app, or [copy the portable version](docs/install.md#copy-the-files-yourself).

## Supported devices

| Handheld | Storage | GPS |
|---|---|---|
| Palm OS 5 | SD card | Bluetooth |
| Nokia 9300i and 9500 (preview) | MMC or phone memory | Bluetooth |
| Windows Mobile or Pocket PC 2003 | Internal storage or SD card | Built-in or Bluetooth on a COM port |

The Palm and Windows Mobile versions use a touchscreen. The [Series 80 version](docs/series80.md#keyboard) uses the keyboard and the four buttons beside the screen. You can browse maps and plan trips without a GPS receiver. For live directions, use a receiver that sends NMEA.

I tested the Series 80 build in Frond on the Nokia 9300i and 9500 with a virtual Bluetooth GPS receiver. I haven’t tested either phone on hardware.

I tested Bluetooth navigation in Frond on a Palm T\|X and opened maps from a FAT16 card on a Treo 650 GSM and Zire 72. I haven’t tested on Palm hardware.

Windows Mobile tests in Frond covered Pocket PC 2003, Windows Mobile 5 and Windows Mobile 6 on the HP iPAQ h4350, rx5915 and 210. Earlier versions have also run on a physical Windows Mobile 5 handheld.

## Map Builder

Choose a region to see the map date, download size and space needed on the handheld. Map Builder includes Java, the map converter, the Windows Mobile app and its map updater.

| Computer | Open after extracting |
|---|---|
| Windows x64 | `Navit Pocket Map Builder.exe` |
| Ubuntu 24.04 x64 or Debian 13 amd64 | `bin/Navit Pocket Map Builder` |

On Windows, save card images on an NTFS drive. The Linux package is built on Ubuntu 24.04 and tested on Debian 13.

[Make a custom map](docs/maps.md#make-a-map) · [Update a map](docs/maps.md#update-a-map) · [Keep several regions on one card](docs/maps.md#keep-several-regions-on-one-card) · [Switch maps on Palm](docs/palm.md#switch-maps)

## Controls

On Palm and Windows Mobile, drag the map to look around. Dragging or tapping the right edge shows **+** and **−** for four seconds. The up and down keys also zoom.

| On the map | Palm OS | Windows Mobile |
|---|---|---|
| Add a stop or clear the route | [Bottom left](docs/palm.md#try-a-route) | [Bottom left](docs/navigation.md#plan-a-trip) |
| Change travel mode | **Menu** → signpost | **Menu** → signpost |
| Check reception | **Menu** → [**GPS**](docs/palm.md#bluetooth-gps) | **Menu** → [**GPS**](docs/navigation.md#set-up-gps) |
| Quit | **Menu** → power symbol | **Menu** → power symbol |

Tap the three lines at the bottom right for **Menu**. On Windows Mobile you can also [remove a point](docs/navigation.md#use-the-map) or [repeat a search](docs/navigation.md#find-a-place).

Windows Mobile also has spoken directions, [GPX recording and playback](docs/navigation.md#gpx-tracks) and an optional [Today shortcut](docs/install.md#install-on-the-handheld).

## Screenshots

### Palm T\|X

| Main menu | Nearby | Turn guidance |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-palm-menu.png" alt="Palm main menu with Search, Nearby, Favourites, History, GPS and Settings" width="160"> | <img src="docs/navit-pocket-palm-nearby.png" alt="Places near Calgary Airport with distances in metres" width="160"> | <img src="docs/navit-pocket-palm-turn.png" alt="Right turn in 300 metres with 5.1 km remaining and estimated arrival time" width="160"> |

### Windows Mobile 5

| Main menu | Nearby | Turn guidance |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-menu.png" alt="Windows Mobile main menu with map, travel, compass and quit shortcuts" width="160"> | <img src="docs/navit-pocket-nearby.png" alt="Nearby places with search and category buttons" width="160"> | <img src="docs/navit-pocket-route.png" alt="Day route with the next turn, remaining distance and arrival time" width="160"> |

## Build from source

The [build guide](docs/build.md) covers all three handheld apps, the Windows Mobile installer and the Java and Python map builders.

## Licence and credits

Navit Pocket is maintained by rm. See the [upstream Navit README](upstream/README.md), [COPYING](upstream/COPYING), [GPL-2](upstream/GPL-2) and [LGPL-2](upstream/LGPL-2).

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

For help or to report a problem, join [my Discord](https://discord.gg/9Wun47jGC6) and post in **#navit-pocket**.

Maps made from Geofabrik extracts use OpenStreetMap data under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The map manifest records the source snapshot and conversion settings.
