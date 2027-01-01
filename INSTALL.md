# Installation

You need the GOG offline installer of Pizza Connection 2 (`setup_pizza_connection_2_….exe`) or an installed copy.
Requirements: [README.md](README.md#requirements).

## AppImage

Download the AppImage and its `.sha256` file from the [1.0.0 release page](https://github.com/sergen213/pizza2-native/releases/tag/v1.0.0). What is new is in the
[changelog](CHANGELOG.md). To get the newest state, build the file yourself ([BUILDING.md](BUILDING.md)).

```sh
sha256sum --check PizzaConnection2-Native-*-x86_64.AppImage.sha256
chmod +x PizzaConnection2-Native-*-x86_64.AppImage
./PizzaConnection2-Native-*-x86_64.AppImage
```

In the launcher choose the GOG installer. The game is copied once (about 455 MB) and checked; the installer is only read
and is not needed again except for repairs. Then press Play.

The same without the launcher:

```sh
./PizzaConnection2-Native-*-x86_64.AppImage --import-gog setup_pizza_connection_2_….exe
./PizzaConnection2-Native-*-x86_64.AppImage --verify-installation
./PizzaConnection2-Native-*-x86_64.AppImage --skip-launcher
```

## Enhanced pictures

The redrawn pictures of Enhanced mode are a second file, the art pack `PizzaConnection2-Native-Art-1.tar` (888 MB). You do not need it: without it
Classic mode is complete, and Enhanced mode has the wide view with the original pictures; menus and other fixed pages then have black bars at the sides.

There are three ways to get it:

- **In the launcher:** click "Download enhanced pictures", on the first page or on the page "Display". The file is downloaded, checked and installed, and
  the artwork is switched to Enhanced.
- **By hand:** download `PizzaConnection2-Native-Art-1.tar` from the [0.2.1 release](https://github.com/sergen213/pizza2-native/releases/tag/v0.2.1), then use "Choose a file..." on
  the page "Display". This also works on a computer without internet.
- **Without the launcher:**

  ```sh
  ./PizzaConnection2-Native-*-x86_64.AppImage --install-art PizzaConnection2-Native-Art-1.tar
  ```

You need it only once. It stays when you update the program, and later versions use the same file as long as its number is the same. After the
installation you can delete the downloaded file.

To remove it, use "Remove" on the page "Display", or delete the folder `~/.local/share/pizza2-native/art`. The game then shows the original pictures again.

## Where things are

| Path | Content |
|---|---|
| `~/.local/share/pizza2-native/installations` | imported game |
| `~/.local/share/pizza2-native/program-content.bin` | Texts, pictures and tables read from `fastfood2.exe` at import. If lost, the game recreates this file at startup from the executable. If both are missing, select the imported copy in the launcher and choose Repair with the original installer. |
| `~/.local/share/pizza2-native/saves` | saved games |
| `~/.local/share/pizza2-native/art` | enhanced pictures, if you installed them (885 MB) |
| `~/.config/pizza2-native` | settings: `config.ini` for this program, `registry.ini` for the options inside the game |
| `~/.local/state/pizza2-native/logs` | logs |

## Update and remove

To update, replace the AppImage. The imported game, enhanced pictures, settings and saved games stay; nothing has to be imported again. If your first
version was 0.1.0, start the game once before you delete `fastfood2.exe` from the imported copy, because `program-content.bin` is only
made then.

**From 0.2.0 or 0.1.0:** those versions had the enhanced pictures inside the AppImage. Get them [once](#enhanced-pictures) after the update; until then
Enhanced mode shows the original pictures.

To remove everything, delete the AppImage and the three `pizza2-native` directories
above. **That includes your saved games**; copy `saves` first if you want to keep them.

Something does not work: [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
