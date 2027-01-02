# Navit Pocket

Offline GPS navigation for Palm OS 5, Windows Mobile, Pocket PC 2003 and Nokia Series 80. Search for a place, add stops and get directions in English or French by car, by bike or on foot.

[Download Navit Pocket](https://github.com/roge-rm/navit-pocket/releases/latest) · [Ready-made maps](https://github.com/roge-rm/navit-pocket-maps/releases/latest) · [PDA apps](https://hunke.ws/pda/) · [Discord](https://discord.gg/9Wun47jGC6)

<p align="center">
  <img src="docs/navit-pocket-s80-day.png" alt="Nokia 9500 showing the route from Calgary Airport to Airside Link NE and a left turn in 1.6 km" width="640">
</p>

[Quick start](#quick-start) · [Supported devices](#supported-devices) · [Install](#install) · [Map Builder](#map-builder) · [Plan a trip](#plan-a-trip) · [Controls](#controls) · [Screenshots](#screenshots) · [Build from source](#build-from-source)

## Quick start

1. Get [Navit.prc for Palm OS](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.prc), [Navit.sis for Series 80](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.sis) or [Map Builder for Windows Mobile](#map-builder).
2. Pick a [ready-made map](https://github.com/roge-rm/navit-pocket-maps/releases/latest) or choose a region in Map Builder. All three versions use the same maps.
3. [Install Navit Pocket](#install) and open it on the handheld.
4. [Plan a trip](#plan-a-trip). You can browse and plan without GPS. Connect a receiver for directions as you travel.

## Supported devices

| Platform | Tested in Frond | Storage | GPS |
|---|---|---|---|
| [Palm OS 5](docs/palm.md) | Palm T\|X, Treo 650 GSM, Zire 72 | SD card | Bluetooth |
| [Nokia Series 80](docs/series80.md) | Nokia 9300i and 9500 | MMC or phone memory | Bluetooth |
| [Pocket PC 2003 and Windows Mobile 5 and 6](docs/install.md) | HP iPAQ h4350, rx5915 and 210 | SD card or internal storage | Built-in or Bluetooth on a COM port |

I tested the current apps in Frond, including Bluetooth navigation on the T\|X and both Nokias. Earlier versions also ran on a physical Windows Mobile 5 handheld. I haven’t tested on Palm or Nokia hardware.

## Install

Extract the map ZIP and copy its `maps` folder into `navit` at the root of the card. Map Builder can do this for you on Windows Mobile.

Older maps still work. For faster address searches across a region, [update your map](docs/maps.md#update-a-map). The search index is inside `map.bin`.

### Palm OS 5

Copy `Navit.prc` to `PALM/Launcher` on the SD card or install it with HotSync. Use FAT16 on the Treo 650 and Zire 72. In **Applications**, choose the card if needed and open **Navit**. See [installing and updating on Palm](docs/palm.md#install).

### Nokia Series 80

The Series 80 developer preview is unsigned and uses a test UID. Copy `Navit.sis` to the MMC and open it in **Office** → **File manager**. Choose **Communicator** to keep the app on the phone when you change cards. Add **Navit Pocket** to **Desk** and open it. See [installing and updating on Series 80](docs/series80.md#install).

### Windows Mobile and Pocket PC

In [Map Builder](#map-builder), choose **Install or update**, pick a region and select your card or a folder on your computer. Click **Install**. If you chose a folder, copy the resulting `navit` folder to the card or internal storage. Open `navit/navit.exe` on the handheld.

You can also use the [handheld installer](docs/install.md#install-on-the-handheld) to add a **Today** shortcut or [copy the portable version](docs/install.md#copy-the-files-yourself).

## Map Builder

[Download Map Builder](https://github.com/roge-rm/navit-pocket/releases/latest) for your computer and extract the archive. It includes Java, the map converter, the Windows Mobile app and its map updater.

| Computer | Open after extracting |
|---|---|
| Windows x64 | `Navit Pocket Map Builder.exe` |
| Ubuntu 24.04 x64 or Debian 13 amd64 | `bin/Navit Pocket Map Builder` |

Choose a region to see the map date, download size and space needed on the handheld. On Windows, save card images on an NTFS drive. The Linux package is built on Ubuntu 24.04 and tested on Debian 13.

[Make a custom map](docs/maps.md#make-a-map) · [Update a map](docs/maps.md#update-a-map) · [Keep several regions on one card](docs/maps.md#keep-several-regions-on-one-card) · [Switch maps on Palm](docs/palm.md#switch-maps)

## Plan a trip

Open **Search** and type an address such as `1601 Airport Rd NE, Calgary`, a town or a business name. On Series 80 you can start typing on the map. **Nearby** lists places around the map centre.

Pick a result and choose **Go here**. To plan a trip first, open **Route**, choose **From** and **To**, then pick **Driving**, **Cycling** or **Walking**.

Add stops in the order you want to visit them. With a GPS receiver that sends NMEA, Navit Pocket follows your position and works out a new route if you miss a turn.

| Guide | Plan a route | Connect a receiver |
|---|---|---|
| Palm OS | [Set the start and preview a trip](docs/palm.md#try-a-route) | [Bluetooth GPS](docs/palm.md#bluetooth-gps) |
| Series 80 | [Search farther away and add stops](docs/series80.md#plan-a-route) | [Pair a receiver](docs/series80.md#bluetooth-gps) |
| Windows Mobile | [Reorder stops and try another route](docs/navigation.md#plan-a-trip) | [Connect a receiver](docs/navigation.md#set-up-gps) |

Windows Mobile also has spoken directions and [GPX recording and playback](docs/navigation.md#gpx-tracks). You can [remove a point](docs/navigation.md#use-the-map) or [repeat a search](docs/navigation.md#find-a-place).

## Controls

| On the map | Palm OS and Windows Mobile | Nokia Series 80 |
|---|---|---|
| Open the menu | Tap the three lines at bottom right | **Esc** |
| Look around | Drag the map | Arrow keys |
| Zoom | Tap **+** or **−**, or use the up and down keys | **+** or **−** |
| Manage stops or clear the route | Tap the route line at bottom left | **Esc** then **3** |
| Change travel mode | Open **Route** and tap a mode | **Esc** then **3**, select **Travel mode** and press left or right |
| Check GPS reception | **Menu** → **GPS** | **Esc** then **7** |
| Quit | **Menu** → power symbol | **Menu** → **Quit** |

Touchscreen zoom buttons stay visible by default. If you set them to hide, tap the right edge to show them again. On Nokia, use the four buttons beside the screen for the commands next to them. Press **Space** to return to your position. See [keyboard shortcuts](docs/series80.md#keyboard).

## Screenshots

### Nokia Series 80

| Nokia 9300i · Main menu |
|:---:|
| <img src="docs/navit-pocket-s80-menu.png" alt="Eight numbered menu choices with Open, Map, Centre and Quit beside the screen" width="640"> |

| Nokia 9500 · Night driving in French |
|:---:|
| <img src="docs/navit-pocket-s80-night.png" alt="Night map with a right turn in 51 metres and 12.3 km remaining" width="640"> |

### Palm T\|X

| Main menu | Calgary to central Edmonton | Turn guidance |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-palm-menu.png" alt="Palm menu with Search, Nearby, Favourites, History, GPS and Settings" width="160"> | <img src="docs/navit-pocket-palm-preview.png" alt="Preview of a 292 km drive past Red Deer" width="160"> | <img src="docs/navit-pocket-palm-turn.png" alt="Left turn in 1.4 km with 13 km remaining" width="160"> |

### HP iPAQ rx5915 · Windows Mobile 5

| Main menu | Travel modes in French | Night driving |
|:---:|:---:|:---:|
| <img src="docs/navit-pocket-menu.png" alt="Windows Mobile menu with map, travel, compass and quit shortcuts" width="160"> | <img src="docs/navit-pocket-fr-travel.png" alt="French controls for driving, cycling, walking, trips, compass and tracks" width="160"> | <img src="docs/navit-pocket-route.png" alt="Keep right in 1.6 km on a 279 km trip via Airside Link NE" width="160"> |

## Build from source

The [build guide](docs/build.md) covers all three handheld apps, the Windows Mobile installer and the Java and Python map builders.

## Licence and credits

Navit Pocket is maintained by rm. See the [upstream Navit README](upstream/README.md), [COPYING](upstream/COPYING), [GPL-2](upstream/GPL-2) and [LGPL-2](upstream/LGPL-2).

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).

For help or to report a problem, join [my Discord](https://discord.gg/9Wun47jGC6) and post in **#navit-pocket**.

Maps made from Geofabrik extracts use OpenStreetMap data under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The map manifest records the source snapshot and conversion settings.
