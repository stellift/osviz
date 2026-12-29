# ![osviz](assets/logo.png)

Drag a window from one Linux PC to another PC's screen. Mouse, keyboard and clipboard work there too, over SSH.

The app keeps running on the first PC, which sees the second one as an extra monitor.

## Install

Get the `.deb`, `.rpm` or Arch package from the [releases page](https://github.com/stellift/osviz/releases):

- `osviz-source` on the PC that runs the apps
- `osviz-viewer` on the PC that shows them

Or use the script, with `source` or `viewer`:

```sh
curl -fsSLO https://github.com/stellift/osviz/releases/latest/download/install.sh
sh install.sh viewer
```

Builds are x86-64 with AVX2 and glibc. The source PC must accept SSH connections.

## Use

On the PC that shows the windows:

```sh
osviz-viewer ssh HOST osviz-source
```

Then, on `HOST`, drag a window past the edge of the screen. F11 toggles fullscreen. Close the viewer to remove the monitor.

## Support

The viewer needs GTK 4. The source needs Wayland and either Hyprland, Sway, or a desktop portal with remote desktop and virtual monitors.

| Source | Status |
| --- | --- |
| Sway | tested |
| GNOME | tested with a mock portal |
| Hyprland | not tested on a real session |
| Others | not tested |

## Build

Needs [Blood](https://github.com/anomalyco/blood) 0.0.22, Clang, pkg-config, wayland-scanner, and the GTK 4, GStreamer, PipeWire, Wayland and xkbcommon headers.

```sh
make
build/osviz-viewer build/osviz-source demo
```

## License

[WTFPL](LICENSE)
