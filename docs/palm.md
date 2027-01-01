# Navit Pocket on Palm OS 5

[Back to the README](../README.md)

[Install](#install) · [Try a route](#try-a-route) · [Bluetooth GPS](#bluetooth-gps) · [Switch maps](#switch-maps) · [Find another town](#find-another-town) · [Coverage](#coverage)

## Install

1. Download [Navit.prc](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.prc). Install it with HotSync or copy it to `/PALM/Launcher/Navit.prc` on an SD card. Use FAT16 on the Treo 650 and Zire 72.
2. If you already have a Navit Pocket card with `/navit/maps/map.bin`, use it as is. Otherwise extract a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest) and copy its `maps` folder into `/navit` on the card. You can also [make a map](maps.md) with Map Builder.
3. Open **Navit** in Applications. Choose the card first if you copied the app there.

To update, quit Navit and replace just `Navit.prc`. Favourites, history and settings are saved on the handheld. Keep the card inserted when running the app from it. If you installed the app in main memory and see a map read error, put the card back and tap **Retry**.

## Try a route

1. Open **Menu** and tap **Search**. Enter a street, house number or place name. Tap **Find**. Try `1601` for 1601 Airport Road NE.
2. Choose a result and tap **Go here**. The first route starts at the map centre. To change the start, tap a map point or a result and choose **Start here**.
3. Tap **Route**, then tap the travel mode to choose between **Driving**, **Cycling** and **Walking**. Tap **Preview** to recalculate.
4. To visit another place on the way, select it and tap **Add stop**. Use **Route** → **Stops** to move or remove an intermediate stop. Tap **Preview** after editing. **Clear route** keeps the start.

**Nearby** orders places by straight-line distance from the map centre. A road route can be much longer. **Save favourite** adds the place to **Favourites**. Tap a favourite and choose **Remove** to delete it. **History** keeps the last 16 destinations with a successful route.

Drag to pan or tap the right edge to show the zoom buttons. Tap **+** or **−** to zoom or use the up and down keys. The buttons hide after four seconds. Tap **Zoom** under **Menu** → **Settings** to keep them on screen.

Zooming out over a very dense city such as central London can show **Map error**. Zoom in again to get the map back.

The top row of **Menu** opens the map, travel modes and route, then has the power button to quit.

The bottom bar opens **Route** on the left and **Menu** on the right. Tap the centre to change travel mode or check a connected receiver. **Menu** → **Settings** lets you change language, rotate the screen, show the keyboard or return to the starting view. Tap **Night map** for darker colours or **Day map** to switch back. Navit remembers the setting. Rotation and the on-screen keyboard depend on the handheld.

## Bluetooth GPS

1. Open **Menu** → **GPS** → **Connect**. Choose a Bluetooth serial receiver that sends NMEA. In Frond choose **Frond GPS**, enter 1234 and add it to the trusted devices.
2. Tap **Follow GPS**. Pick a destination and tap **Go here**, or follow an existing route. Drag the map to look around and tap **Follow GPS** again to return.
3. After sleep, reconnect to the trusted receiver and tap **Follow GPS**. To stop using the receiver, tap **Disconnect**.

During guidance the bottom bar shows the distance left, including later stops. Driving shows the estimated arrival time on the handheld clock, based on road type. Cycling shows speed and walking shows course.

The GPS screen shows speed, course and satellites used when available. The map holds the last position in grey when the receiver loses its fix or goes quiet for four seconds. Turn prompts come from the shape of the route, so bends can produce prompts too.

## Switch maps

Put the main map at `/navit/maps/map.bin`. Use Map Builder to add regions or put each extra map in its own folder, for example `/navit/regions/Alberta/map.bin`. Use up to 48 letters (A to Z), numbers, spaces, underscores or hyphens for the folder name.

Open **Menu** → **Settings** → **Maps** and tap a map. Palm remembers your choice. Switching clears the current trip. **Cancel** keeps the old map and trip. If the saved region is missing at launch, the app tries the main map.

The list holds the main map and up to 39 extra regions. An extra region opens near a large town in the index. Try **Map centre** in **Settings** to return there. Favourites and history are shared across maps.

## Find another town

Open **Menu** → **Search**, type a town name and tap **Towns**. This searches towns and districts across the active map. Choose a result and tap **Show** to see the map or **Search here** to look for a street or address nearby. Try Edmonton, then search for `101` with **Find**.

The town search uses the country index in the map. It can find a distant town even when the trip is too long to calculate. To plan a local trip there, use **Start here** on a point near the destination first.

## Preview a longer drive

Select **Driving** in **Route**. From the default airport start, search for `Nisku` with **Towns** and tap **Go here**. The map shows the route, its length, both endpoints and larger towns along the way. Tap **+** to zoom in. The overview uses only roads from the routing graph. At street level the app loads the full local map again. Open **Route** and tap the distance to recalculate and see the whole trip.

## Coverage

Search starts in the detailed area in memory, up to about 5.8 km across at Calgary. At closer zoom levels a fresh map view loads about 2.5 km across. Tap **Farther** to search an area about 12.6 km across around the map centre. If there are no local matches, the search expands automatically. Try `Airside Link` from the airport. Tap **Cancel** to return to the first results. Pan to load a different area. Zoom in from the overview to search. Up to 40 matches are shown. A street result uses a nearby vertex on that street. House numbers and business names depend on the map.

A trip can have six intermediate stops. The local graph checks travel permissions, one-way roads and mapped turn restrictions. Points snap to an accessible segment within about 300 m. Longer drives load local roads around each stop and highways and ramps between stops. This can miss routes that depend on secondary roads. Dense areas, many stops and wide detours can exceed the memory limits. Cycling and walking still use the local graph, with stops within about 6.9 km east to west and north to south at Calgary.

The line on the map ends at the snapped point and the numbered marker shows the selected location. If the route ends at least 30 m from the destination, the map shows the remaining straight-line distance. Route lengths account for latitude along the path. Nearby uses the latitude of the map centre. Routes stay within one map. The Windows Mobile and Palm routing engines can choose different roads.

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), licensed under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
