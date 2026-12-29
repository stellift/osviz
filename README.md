# osviz

Move a running window from a Hyprland machine to a GNOME one. Mouse, keyboard and clipboard follow it over SSH.

The app keeps running on the first machine. This is an early prototype and has not been tested on a live Hyprland session yet.

## Build

Prebuilt Linux x86-64 binaries are on the [releases page](https://github.com/stellift/osviz/releases).

Needs [Blood](https://github.com/anomalyco/blood) 0.0.22, Clang, wayland-scanner, and the GTK 4, GStreamer, Wayland and xkbcommon headers.

```sh
make
build/osviz-viewer build/osviz-source demo
```

## Use

Copy `build/osviz-source` to `~/.local/bin` on the Hyprland machine and add to `hyprland.lua`:

```lua
hl.bind("SUPER + SHIFT + right", hl.dsp.exec_cmd("~/.local/bin/osviz-source send"))
hl.bind("SUPER + mouse:272", hl.dsp.exec_cmd("~/.local/bin/osviz-source dropped right"), { release = true, non_consuming = true })
```

On the GNOME machine:

```sh
build/osviz-viewer ssh HOST .local/bin/osviz-source
```

Press the shortcut, or drag a window to the right edge. Close it to send it back.

## License

[WTFPL](LICENSE)
