# Make and update maps

[Back to the README](../README.md)

## Make a map

For other regions or newer data, build a map from OpenStreetMap.

Map Builder puts the search index inside `map.bin`. You can search offline across the region. House numbers, business names and postal codes depend on what people have mapped. A postal code takes you to one mapped point for that code in the town.

Older maps still work. Searches can take longer and miss places farther away. Rebuild the map to add the index.

1. Under **Advanced** → **Build map**, search for a **Geofabrik region**. Select it and click **Check download** for the date and download size. If you already have an OpenStreetMap extract, choose **Local PBF file** and enter its source date.
2. Choose a **Map profile**. If you need a **Default country**, use a two-letter code such as `CA` or `NO`.
3. Pick a **New map folder** and click **Build map**. Keep this folder for [updates](#update-a-map).

During a download, the bottom of the window shows how much has arrived and the transfer speed. If the server gives a file size, you also see the percentage and estimated time left. After three seconds without data, a counter shows how long you’ve been waiting.

| Profile | What goes on the map |
|---|---|
| **Car** | Roads, address search and places for **Nearby** |
| **Car with more detail** | Adds buildings, land cover, small waterways, paths and minor service roads |
| **Walking** | Paths, steps, crossings, bridge markers, minor service roads, buildings, land cover, small waterways and places |
| **Cycling** | Paths, cycleways, steps, crossings, bridge markers, minor service roads, land cover, small waterways and places |
| **All-purpose** | All the details above for switching between travel modes |
| **Custom** | Choose each of those details separately and whether to keep points of interest |

### Export a custom map

If you made your map with Map Builder, open **Advanced** → **Custom install**, select the map folder and choose where Navit will run.

| Install mode | What to do on the handheld |
|---|---|
| **Run from SD** | Open `navit/navit.exe` on the card. Leave about 2 MiB free on the handheld for a copy of the program, which makes the next start faster. Bookmarks and History stay on the card. |
| **Copy to internal storage** | Copy the whole `navit` folder to internal storage. Open `navit.exe` there. You can remove the card after copying. |

1. Enter **Card capacity (MiB)**. For an internal install, also enter **Free space on device (MiB)**.
2. Choose an **Export format** and a new output location, then click **Export install**.
3. For **Copyable folder**, copy the contents to the root of the card. For **SD card image**, write the FAT16 image to a spare card with an image writer. Writing an image erases the card.

Keep your existing installation if you already use Navit. See [Update a map](#update-a-map) before replacing any files.

## Keep several regions on one card

Quit Navit. In Map Builder, choose **Install or update** → **Add or update a region**. Select a region and your existing `navit` folder, then click **Add or update a region**.

On the handheld, tap **Settings**, **Maps**, select the region and restart Navit. Pick **Main map** to switch back.

Tap **Remove maps** to see the size of unused regions and backups. Tap a map and confirm to delete it. You can’t remove the active map or the one selected for the next start. Check the new map before deleting a backup.

The map keeps the last position. If it opens outside the new region, use **Search** to find a town there and tap **View on map**.

Only one map is open at a time. For a route across a border, build one map covering the trip. Bookmarks, History and GPS settings are shared. If the extra map is missing, Navit opens the main map.

## Update a map

Choose your card or `navit` folder to see **Installed maps**. Map Builder compares the dates in the map manifests with the ready-made downloads. A missing date or region ID shows as **Unknown**.

Quit Navit. In Map Builder, choose **Install or update** → **Replace main map**. Choose the region, check its date, select your `navit` folder and click **Replace main map**. Leave room for the previous map while the files are switched.

For an extra region, use [**Add or update a region**](#keep-several-regions-on-one-card) again.

### Update a custom map

In **Advanced** → **Custom map updates**, choose **Refresh saved map** and select the map folder you kept. Map Builder reads the region, profile and detail options from `manifest.json`. For a local extract, use **Build map** with the new PBF file.

#### Run from SD

Put the card in your computer. Choose **Update Run from SD**, then select the new map folder and the existing `navit` folder on the card. Use one Map Builder window at a time for that card.

#### Internal storage

The updater on the handheld only works with `\iPAQ File Store\navit`. If your device uses a different path, use **Run from SD** for updates through Map Builder.

To update that folder, choose **Export update card**. Copy the exported files to a spare card or write the update image to it. Open `navit-update.exe` on the card. If the update is interrupted, run the updater again before opening Navit.
