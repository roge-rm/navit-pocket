# Navit Pocket on Series 80

[Back to the README](../README.md)

[Install](#install) · [Keyboard](#keyboard) · [Plan a route](#plan-a-route) · [Maps](#maps) · [Bluetooth GPS](#bluetooth-gps)

## Install

Tested in Frond on the Nokia 9300i and 9500 with simulated GPS. This unsigned preview uses a test UID and has not been tested on hardware.

1. Copy [Navit.sis](https://github.com/roge-rm/navit-pocket/releases/latest/download/Navit.sis) to an MMC. Extract a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest) and copy its `maps` folder into `Navit` on the card. You should have `D:\Navit\maps\map.bin`.
2. Open **Office** → **File manager** and open the SIS. Choose **Communicator** to keep the app on the phone when you change cards. Only install the SIS if you trust its source.
3. Add **Navit Pocket** to **Desk** and open it.

To update, quit Navit Pocket and open the new SIS. Choose **Replace**. Keep your existing maps. The app saves favourites, history, language and the selected map on the phone when you quit.

## Keyboard

Use the four buttons beside the screen for the commands next to them. Press **Esc** on the map for the menu, then press a number.

| Key | Opens | Key | Opens |
|---|---|---|---|
| 1 | Search | 5 | History |
| 2 | Nearby | 6 | Maps |
| 3 | Route | 7 | GPS |
| 4 | Favourites | 8 | Settings |

Use the arrow keys to move the map, **+** and **−** to zoom and **Enter** to choose a point. Press **Space** to return to your position or the starting view. To exit, choose **Menu** → **Quit**.

## Plan a route

Type a name or street number on the map. For places farther away, choose **More** → **Wider area** or **Towns**. Choose **Show** to browse around a result. To plan a trip from there, press **Enter** on the map and choose **Start here**.

Choose **Route here** on a result to start guidance. Open **Route** → **Stops** to add up to six intermediate stops or remove one. **Clear route** ends guidance. Choose driving, cycling or walking in **Settings**. Walking and cycling routes are for local trips.

If you leave the planned route, the app works out a new one from where you are and keeps your remaining stops.

In a city with many streets, the length of a drive depends on how much of the map fits in memory. If you see **Route too large**, try a nearer destination.

## Maps

Use `Navit\maps\map.bin` for the main map and a separate folder for each extra region, such as `Navit\regions\Monaco\map.bin`. Use up to 48 letters, digits, spaces, hyphens or underscores for the folder name. The app lists up to 40 maps across the MMC and phone memory.

Choose **Maps** to switch regions. Opening another map clears the trip. After changing cards, choose **Maps** → **Rescan** and open a map. Keep the card inserted if you installed the app on it.

## Bluetooth GPS

Use a Bluetooth Classic serial GPS receiver that sends NMEA.

1. Make the receiver discoverable. Open **GPS** → **Find GPS**. If the phone asks, switch Bluetooth on.
2. If the receiver needs pairing, choose **Pair**. Select it in the phone’s list, enter its PIN and close the pairing window. In Frond, choose **Frond GPS** and use the default PIN `1234`.
3. In Navit Pocket’s **Receivers** list, choose the receiver and press **Connect**. Use **Rescan** if it hasn’t appeared yet.

The GPS screen shows connection status, fix, satellites used and speed when available. A lost fix pauses guidance. If the Bluetooth connection drops, the phone tries to reconnect. If the map shows **GPS disconnected**, open **GPS** and choose **Connect**. Your remaining stops stay on the route.

**Disconnect** ends the connection. **Change** lets you choose another receiver.
