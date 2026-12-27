# Installation

You need the GOG offline installer of Pizza Connection 2 (`setup_pizza_connection_2_….exe`) or an installed copy.
Requirements: [README.md](README.md#requirements).

## AppImage

Released versions are on the project's [release page](https://github.com/sergen213/pizza2-native/releases). Version 0.1.0 there still runs the program from
your copy; what has changed since then is in the [changelog](CHANGELOG.md). To get the newest state, build the file yourself ([BUILDING.md](BUILDING.md)).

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

## Where things are

| Path | Content |
|---|---|
| `~/.local/share/pizza2-native/installations` | imported game |
| `~/.local/share/pizza2-native/program-content.bin` | texts, pictures and tables read from your copy's program (`fastfood2.exe`) at the import; the game does not need that program again. When this file is missing, the next start makes it from the program |
| `~/.local/share/pizza2-native/saves` | saved games |
| `~/.config/pizza2-native` | settings: `config.ini` for this program, `registry.ini` for the options inside the game |
| `~/.local/state/pizza2-native/logs` | logs |

## Update and remove

To update, replace the AppImage. The imported game, settings and saved games stay; nothing has to be imported again. If your first
version was 0.1.0, start the game once before you delete `fastfood2.exe` from the imported copy, because `program-content.bin` is only
made then.

To remove everything, delete the AppImage and the three `pizza2-native` directories
above. **That includes your saved games**; copy `saves` first if you want to keep them.

Something does not work: [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
