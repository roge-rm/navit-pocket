# Navit Pocket on Palm OS 5

[Back to the README](../README.md)

[Install](#install) · [Try a route](#try-a-route) · [Bluetooth GPS](#bluetooth-gps) · [Switch maps](#switch-maps) · [Find another town](#find-another-town) · [Coverage](#coverage)

## Install

1. Download [Navit.prc](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.prc). Install it with HotSync or copy it to `/PALM/Launcher/Navit.prc` on an SD card. Use FAT16 on the Treo 650 and Zire 72.
2. If you already have a Navit Pocket card with `/navit/maps/map.bin`, use it as is. Otherwise extract a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest) and copy its `maps` folder into `/navit` on the card. You can also [make a map](maps.md) with Map Builder.
3. Open **Navit** in Applications. Choose the card first if you copied the app there.

To update, quit Navit and replace just `Navit.prc`. Favourites, history and settings are saved on the handheld. Keep the card inserted when running the app from it. If you installed the app in main memory and see a map read error, put the card back and tap **Retry**.

## Try a route

1. Open **Menu** and tap **Search**. Type `1601 Airport Rd NE, Calgary` and tap **Find**. You can also enter a street, a town, a postal code or a business name.
2. Pick a result and tap **Go here**. To plan a trip first, open **Route**. Tap **From** to change the start and **To** to choose your destination. Navit uses your GPS position when available unless you set a start yourself.
3. Choose **Driving**, **Cycling** or **Walking**. Tap **Add stop** for places to visit on the way. In **Stops** you can move or remove them.
4. Tap **Calculate** after editing the trip. **Preview** shows the route again. Tap **Start guidance** to navigate from your GPS position. If your receiver is disconnected, the GPS screen opens.

**Nearby** orders places by straight-line distance from the map centre. A road route can be much longer. **Save favourite** adds the place to **Favourites**. Tap a favourite and choose **Remove** to delete it. **History** keeps the last 16 destinations with a successful route.

<img src="navit-pocket-palm-nearby.png" alt="Nearby places listed by distance from the map centre" width="200">

Drag to pan. Tap **+** or **−** to zoom or use the up and down keys. **Menu** → **Settings** → **Zoom** lets you hide the buttons after four seconds. Tap the right edge to show them again.

When you zoom out in a dense city, the map may show only the main roads. Zoom in to see the smaller streets.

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

Open **Menu** → **Search**, type `Edmonton` and tap **Find**. Tap **Show** to see the town or **Search here** to look nearby. You can also enter `101 Street NW, Edmonton` in one go. **Towns** limits the list to towns and districts.

The town search uses the country index in the map. It can find a distant town even when the trip is too long to calculate. To plan a local trip there, use **Start here** on a point near the destination first.

## Preview a longer drive

Select **Driving** in **Route**. From the default airport start, search for `Nisku` with **Find** and tap **Go here**. The map shows the route, its length, both endpoints and larger towns along the way. Tap **+** to zoom in. The overview uses only roads from the routing graph. At street level the app loads the full local map again. Open **Route** and tap **Preview** to see the whole trip. If the overview roads have left memory, the preview shows just the route and endpoints.

## Coverage

**Find** checks the [search index](maps.md#make-a-map) in the active map. With an older map, it searches locally, then widens the area if needed. **Farther** searches about 12.6 km across at Calgary. Up to 40 matches are shown. A street result takes you to a point on the street.

A trip can have six intermediate stops. The local graph checks travel permissions, one-way roads and mapped turn restrictions. Points snap to an accessible segment within about 300 m. Longer drives load local roads around each stop and highways and ramps between stops. This can miss routes that depend on secondary roads. Dense areas, many stops and wide detours can exceed the memory limits. Cycling and walking still use the local graph, with stops within about 6.9 km east to west and north to south at Calgary.

The line on the map ends at the snapped point and the numbered marker shows the selected location. If the route ends at least 30 m from the destination, the map shows the remaining straight-line distance. Route lengths account for latitude along the path. Nearby uses the latitude of the map centre. Routes stay within one map. The Windows Mobile and Palm routing engines can choose different roads.

Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), licensed under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
