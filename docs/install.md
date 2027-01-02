# Install or update Navit Pocket on Windows Mobile

[Back to the README](../README.md) · [Palm OS instructions](palm.md)

## Install Navit

[Quick start](../README.md#quick-start) installs the app and a ready-made map together. Leave about 2 MiB free on the handheld for a copy of the program. The map opens in the region you chose.

### Install on the handheld

Copy the [installer ending in `-Setup.exe`](https://github.com/roge-rm/navit-pocket/releases/latest) to the device or card and tap it in File Explorer. Check the folder, then tap **Install**. Open **Navit Pocket** in Programs. You can delete the setup file afterwards.

Tap **Français** to switch the installer to French. On devices with a classic Today screen, tap **Today Off** to switch the shortcut on before installing. To remove it, open setup again, tap **Today On** and confirm. The shortcut lives in internal storage, so keep the card inserted if you installed Navit on it.

To include a map, extract a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest) and put its `maps` folder on the card. Before installing, tap **Copy a map**, open the card and tap **Use folder**. If you replace an existing map, setup keeps it in a numbered backup folder under `maps`. You can delete that backup after checking the new map.

### Copy the files yourself

Extract the [app ZIP ending in `-runtime.zip`](https://github.com/roge-rm/navit-pocket/releases/latest) and a [map ZIP](https://github.com/roge-rm/navit-pocket-maps/releases/latest). Drag `maps` into `navit`, then drag `navit` onto your card or device. Open `navit.exe` in either location. This copy starts near Calgary Airport. To move to your region, tap **Search**, enter a town, tap the magnifying glass, pick a result and tap **View on map**.

## Update Navit

On the handheld, quit Navit and open the new setup EXE. Check that it found the right folder and tap **Update**. Leave **Keep current map** selected to update just the app.

To update from a computer with Map Builder, follow these steps.

1. Quit Navit and open the latest Map Builder.
2. Under **Install or update**, select your card in **Cards**. If you just inserted it, click **Rescan**. You can also choose **Update Navit** and browse to the existing `navit` folder.
3. Choose **Update Navit** and confirm the update.

This installs the version bundled with Map Builder and keeps your maps, Favourites, History, tracks and settings. It replaces `navit.xml`. Keep custom settings in `navit.xml.local`.

If the computer can’t open your device’s storage, copy the whole `navit` folder to your computer, update that copy and copy it back. Keep a backup until you’ve opened the updated app. This also works for map changes.

## Change the language

Open **Settings** → **Display** → **Language** and choose **English** or **Français**. Quit Navit and open it again. In French, the same setting is under **Configuration** → **Affichage** → **Langue**.
