# osviz

Use another Linux PC as an extra monitor for this one's windows. Drag a window across and it shows up on the other screen. Mouse, keyboard and clipboard work there too, all over SSH.

The app keeps running where it was opened. Early prototype.

## Install

`osviz-source` goes on the PC that runs the apps, `osviz-viewer` on the one that shows them. The [releases page](https://github.com/stellift/osviz/releases) has `.deb`, `.rpm` and Arch packages for x86-64.

On any other distro with glibc:

```sh
curl -fsSLO https://github.com/stellift/osviz/releases/latest/download/install.sh
sh install.sh source
sh install.sh viewer
```

## Use

On the PC that shows the windows:

```sh
osviz-viewer ssh HOST osviz-source
```

`HOST` gets a new monitor. Drag windows to it as usual. F11 toggles fullscreen, and closing the viewer removes the monitor.

## Desktops

The viewer runs on any desktop with GTK 4. The source needs a Wayland session with one of:

- a desktop portal with remote desktop and virtual monitors, which asks for permission on the first run
- Hyprland or Sway

Tested on Sway and on GNOME's compositor with a stand-in portal. Hyprland and other desktops have not been tested yet.

## Build

Needs [Blood](https://github.com/anomalyco/blood) 0.0.22, Clang, wayland-scanner, and the GTK 4, GStreamer, PipeWire, Wayland and xkbcommon headers.

```sh
make
build/osviz-viewer build/osviz-source demo
```

## License

[WTFPL](LICENSE)
