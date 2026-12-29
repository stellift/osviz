# osviz

Move a running window from a Hyprland machine to a GNOME one. Mouse, keyboard and clipboard follow it over SSH.

The app keeps running on the first machine. This is an early prototype and has not been tested on a live Hyprland session yet.

## Install

`osviz-source` goes on the Hyprland machine, `osviz-viewer` on the GNOME one. The [releases page](https://github.com/stellift/osviz/releases) has `.deb`, `.rpm` and Arch packages for x86-64.

On any other distro with glibc:

```sh
curl -fsSLO https://github.com/stellift/osviz/releases/latest/download/install.sh
sh install.sh source
sh install.sh viewer
```

## Use

Add to `hyprland.lua`:

```lua
hl.bind("SUPER + SHIFT + right", hl.dsp.exec_cmd("osviz-source send"))
hl.bind("SUPER + mouse:272", hl.dsp.exec_cmd("osviz-source dropped right"), { release = true, non_consuming = true })
```

On the GNOME machine:

```sh
osviz-viewer ssh HOST osviz-source
```

Press the shortcut, or drag a window to the right edge. Close it to send it back.

## Build

Needs [Blood](https://github.com/anomalyco/blood) 0.0.22, Clang, wayland-scanner, and the GTK 4, GStreamer, Wayland and xkbcommon headers.

```sh
make
build/osviz-viewer build/osviz-source demo
```

## License

[WTFPL](LICENSE)
