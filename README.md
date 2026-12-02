# lxqt-mediacontrol-plugin

Compact MPRIS media control plugin for lxqt-panel.

## Features

- Prev / Play-Pause / Next buttons
- Repeat button (None / Playlist / Track)
- Album art from MPRIS metadata
- Right-click menu with Play/Pause, Stop, Prev, Next, Shuffle
- Right-click Play/Pause: seek bar with elapsed/total time
- Hover Play/Pause: tooltip with current title and artist

## Build

> [!IMPORTANT]
> Tested only on Lubuntu 24.04. Operation on other OSs is unverified.

Dependencies (Ubuntu):

```bash
sudo apt-get install qt6-base-dev liblxqt2-dev cmake make g++
```

```bash
cmake -S . -B build
cmake --build build
sudo cmake --install build
```

The panel loads plugins from `/usr/lib/x86_64-linux-gnu/lxqt-panel`; if your prefix is `/usr/local`, copy `build/libmediacontrol.so` there manually.

Add `mediacontrol` to the `plugins=` list in `~/.config/lxqt/panel.conf` and add:

```ini
[mediacontrol]
alignment=Right
type=mediacontrol
```
