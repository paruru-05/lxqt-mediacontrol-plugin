# lxqt-mediacontrol-plugin

Compact MPRIS media control plugin for lxqt-panel.

## Features

- Prev / Play-Pause / Next buttons
- Repeat button (None / Playlist / Track; dimmed while off)
- Album art from MPRIS metadata (with a small on-disk cache)
- Right-click menu with Play/Pause, Stop, Prev, Next, Shuffle
- Right-click menu: player selection (auto-follow the playing player, or pin one)
- Right-click Play/Pause: seek bar with elapsed/total time
- Hover Play/Pause: tooltip with current title and artist
- Event-driven updates via D-Bus signals (no busy polling of the bus)
- Japanese UI translation

## Build

> [!WARNING]
> Verified only in a limited environment. Operation on other OSs is unverified.

Requirements: Qt 6, CMake ≥ 3.18 and liblxqt ≥ 2.3 (LXQt 2.3 or later).
Note: distributions that still ship LXQt 1.x with Qt 5 (e.g. stock Lubuntu 24.04)
cannot build this plugin as-is; use an environment with LXQt 2.3+.

Dependencies (Ubuntu/Debian):

```bash
sudo apt-get install qt6-base-dev qt6-tools-dev qt6-l10n-tools liblxqt2-dev cmake g++ make
```

(`qt6-tools-dev` / `qt6-l10n-tools` provide the translation tooling and are
optional — without them the plugin builds untranslated.)

```bash
cmake -S . -B build
cmake --build build
sudo cmake --install build
```

The plugin is installed into `<prefix>/<libdir>/lxqt-panel` (libdir comes from
GNUInstallDirs). If your panel loads plugins from a different directory (for
example `/usr/lib/x86_64-linux-gnu/lxqt-panel` while your prefix is
`/usr/local`), either configure with `-DCMAKE_INSTALL_PREFIX=/usr` or copy
`build/libmediacontrol.so` into the panel's plugin directory manually.

Add `mediacontrol` to the `plugins=` list in `~/.config/lxqt/panel.conf` and add:

```ini
[mediacontrol]
alignment=Right
type=mediacontrol
```

## License

LGPL-2.1-or-later. See [LICENSE](LICENSE).
