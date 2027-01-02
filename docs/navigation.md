# Navigate with Navit Pocket on Windows Mobile

[Back to the README](../README.md) · [Palm OS instructions](palm.md)

[Use the map](#use-the-map) · [Find a place](#find-a-place) · [Plan a trip](#plan-a-trip) · [Set up GPS](#set-up-gps) · [Travel modes](#travel-modes) · [GPX tracks](#gpx-tracks)

## Use the map

Drag the map with the stylus to look around. Tap **+** or **−** or use the up and down keys to zoom. To hide the buttons, choose **Menu** → **Settings** → **Zoom buttons** → **Hide after 4 seconds**. Drag the map or tap the right edge to show them again.

Tap **Follow GPS** to recentre. If the receiver has no fix, Navit follows the next position it gets.

| Control | What it does |
|---|---|
| Route line, bottom left | Choose a destination or manage your trip |
| Three lines, bottom right | Open the main menu |
| **+** and **−** | Zoom in and out |
| Map, top left of the menu | Return to the map |
| Signpost | Open Travel to change mode or manage tracks |
| Satellite dish in the main menu | Check GPS status |
| Compass | Show the bearing and distance to your waypoint or destination |
| Power symbol, top right | Quit Navit |

Tap a place to open **Map Point**. **Details** shows roads and places there. **Nearby** searches around that point. **Remove point** lets you choose a favourite, route stop, search pin or direct waypoint to remove. Check the name before you confirm. Roads and places in the map stay where they are.

## Find a place

Tap **Menu** → **Search**. Enter an address such as `1601 Airport Rd NE, Calgary`, a street, town, postal code or business name. Tap the magnifying glass or press **Enter**.

<img src="navit-pocket-search.png" alt="Search for T2E6Z8 showing the postal code and Calgary" width="200">

To pick the town, street and house number separately, tap the town icon. Choose the country if asked. Tap **»** to complete the first town or street name in the list.

Tap **Menu** → **Nearby** to see named places near the map centre and how far away they are. Tap **Search** to enter a name or **Categories** to narrow the list. You can leave out apostrophes. **Favourites** opens your saved places and **History** lists past destinations.

Tap a recent search in an empty field to use it again. Navit keeps up to three entries per list. **Clear searches** clears that list. Under **Map Point** → **Nearby**, the categories you last used appear first. Tap **Reset order** to restore the original order.

## Plan a trip

1. Tap the route line at bottom left. **From** starts at your GPS position. To start somewhere else, tap **From**, choose a place and tap **Start here**.
2. Tap the travel mode to change it. Tap **To**, find a place and choose **Go here**. Navit works out the route.
3. Open the route again and tap **Add stop**. If you have several stops, tap **+ Insert here** where you want the new stop. Tap a stop to move or remove it.
4. Tap **Preview** to check the trip or **Start guidance** to follow your GPS position. **Clear route** ends the trip.

<img src="navit-pocket-route-menu.png" alt="Route from GPS to Edmonton Airport with Driving, Add stop and Preview" width="200">

Navit saves the remaining stops when you change the route or close the app. **Replace route** clears the stops. Choose **Add stop** to keep the rest of the trip.

While calculating a route, Navit shows elapsed time and the number of points in the road network it has loaded.

Tap the route line on the map. **Preview** shows the distance and time. Tap **Other route** to try different roads to the next stop, **Usual route** to switch back or **Show map** to see the trip. A new route calculation can reset the choice. Tap **Directions** in the preview to see the turns.

Under **Settings**, **Display**, **Day/night**, choose **Automatic** to use sunrise and sunset at your GPS position, or pick **Day** or **Night**. Before the first fix, **Automatic** uses the handheld clock and the map centre. **Auto zoom** changes the scale with speed. Navit remembers the zoom level, auto zoom and map orientation for each travel mode when you switch modes or quit.

Choose **Direct waypoint** on a place or favourite to point straight to it, even off the road network. For a point on the map, tap the point and choose **Direct waypoint**. The compass uses GPS course while moving and faces north when stopped. **Map** keeps the waypoint, **Clear** removes it. A direct waypoint takes priority over a route on the compass and leaves the road route in place.

To quit, tap **Menu** → **Quit** in the top right. Do this before removing a card Navit is running from or changing the map.

## Set up GPS

Navit checks for a built-in receiver or the GPS port configured in Windows the first time it runs. If Windows has no GPS port listed, Navit tries `COM7`.

1. For Bluetooth, pair the receiver in Windows and set up an outgoing serial port. Note its COM number.
2. Open **Menu** → **Settings** → **GPS settings**. Tap **Detect** to look for a GPS port and connect to it.
3. If Windows lists the receiver as a regular serial port, use the arrows to select it and tap **Connect**. Pick the receiver if the Bluetooth browser opens. Navit saves your choice and retries the port if the connection drops.

For a built-in receiver, open **Details** → **Startup** and choose **While the map loads**. This takes effect the next time you open Navit. For Bluetooth, use **After the map opens** so you can see the receiver picker. If your device has **QuickGPS**, you can open it here to check for satellite data updates.

The bottom left of the map shows `GPS...` while connecting. `GPS 3/12` means three of the twelve satellites in view have a reported signal. The count disappears once you have a fix. `GPS !` indicates a receiver problem. If you lose a fix, **GPS lost** replaces the turn instructions and the last position turns grey. Tap **GPS** in the bottom bar to check the receiver.

For a first fix, stay still outdoors with a clear view of the sky. If **GPS settings** shows **Receiving data**, leave it connected.
Tap **Details** or tap **GPS** in the main menu. Tap the signal bars to see each satellite’s number (PRN) and signal strength (SNR). A dash means the receiver didn’t report a reading. While searching, Navit shows elapsed seconds. After a fix it shows the time to first fix, satellites used, horizontal dilution of precision (HDOP), coordinates, speed and UTC time when available. Receivers that send NMEA GST can also show an estimated horizontal RMS error in metres.

Tap **Reconnect** to reopen the active port. If the Bluetooth browser stays on screen after you select the receiver on Pocket PC 2003, tap **«** in the top bar.

When you quit, Navit saves the last GPS position in `navit/data/center.txt`. The map opens there next time while the receiver looks for a fresh fix. Panning and track replay leave the saved position alone.

## Travel modes

Open **Route** and tap the current mode, or tap **Menu**, then the signpost at the top. Navit remembers the mode you pick. If you use more than one mode, build an **All-purpose** map. Changing modes can't add paths left out of a Car map.

| Mode | Map | During a trip |
|---|---|---|
| **Driving** | Wide view, heading up | Distance left and arrival time |
| **Cycling** | Cycleways in green, heading up | Distance left and speed |
| **Walking** | Footpaths in green, north up | Distance left and GPS course |

On the walking and cycling maps, dashed brown lines are trails, short red bars are steps, orange rings mark crossings and purple rings mark bridges. Coverage depends on the local OpenStreetMap data.

## GPX tracks

Tap **Menu**, the signpost, **Tracks**, then **Record track**. Look for **REC** on the map. Go back to **Tracks** and tap **Stop recording** when you finish. The GPX file is in the installation's `data/tracks` folder and contains your location and time.

To play a recording, select its name in **Tracks**. You can also copy a GPX file with track or route points into that folder. **Replay** replaces the GPS position with one point per second, regardless of the times in the file. Speed is calculated at that rate. **Stop playback** or the end of the file returns you to GPS.
