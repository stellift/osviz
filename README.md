<p align="center">
  <img src="assets/logo.png" alt="osviz" width="720">
</p>

<p align="center">
  Drag windows from one Linux PC to another.
</p>

<p align="center">
  <a href="https://github.com/stellift/osviz/releases/latest"><img src="https://img.shields.io/github/v/release/stellift/osviz?style=flat-square&color=8B5CF6&labelColor=2E1065" alt="Latest release"></a>
  <a href="https://github.com/stellift/osviz/actions/workflows/release.yml"><img src="https://img.shields.io/github/actions/workflow/status/stellift/osviz/release.yml?style=flat-square&labelColor=2E1065" alt="Build"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-WTFPL-6D28D9?style=flat-square&labelColor=2E1065" alt="WTFPL"></a>
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#use">Use</a> ·
  <a href="#where-it-runs">Where it runs</a> ·
  <a href="#build">Build</a>
</p>

---

osviz adds your other PC as an extra monitor. Windows you drag there keep running on the first PC, and you use them with the mouse and keyboard of the second. Clipboard works both ways, images included.

It all goes through SSH. No audio yet.

This is an early version and it has bugs.

## Install

| PC | Program |
| :-- | :-- |
| Runs the apps, accepts SSH | `osviz-source` |
| Shows the windows | `osviz-viewer` |

Download the package from [releases](https://github.com/stellift/osviz/releases/latest) and install it:

```sh
sudo pacman -U ./osviz-*.pkg.tar.zst   # Arch
sudo dnf install ./osviz-*.rpm         # Fedora
sudo apt install ./osviz-*.deb         # Debian 13, Ubuntu 26.04
```

<details>
<summary>Other distros</summary>
<br>

```sh
curl -fsSLO https://github.com/stellift/osviz/releases/latest/download/install.sh
sh install.sh source   # or viewer
```

Installs to `/usr/local/bin` and lists any missing libraries. To remove: `sh install.sh uninstall`.

</details>

x86-64 only. Needs glibc and a CPU with AVX2.

## Use

On the PC that will show the windows:

```sh
osviz-viewer ssh HOST osviz-source
```

This opens a window with the new monitor in it. On `HOST`, drag something past the edge of the screen.

<kbd>F11</kbd> toggles fullscreen. When you close the viewer, the monitor is removed and the windows go back to `HOST`.

## Where it runs

`osviz-viewer` runs on any desktop with GTK 4 and GStreamer. `osviz-source` needs Wayland and one of these:

| Desktop | Uses | Tested |
| :-- | :-- | :-- |
| Sway | wlroots protocols | yes, headless only |
| GNOME | desktop portal | with a mock portal |
| Hyprland | wlroots protocols | not on a real session |
| KDE, others | desktop portal, if it offers virtual monitors | no |

The portal asks for permission on the source PC the first time. If you try it on KDE or Hyprland, please [open an issue](https://github.com/stellift/osviz/issues) and say if it worked.

## Build

Written in [Blood](https://github.com/anomalyco/blood) and C. You need Blood 0.0.22, Clang, pkg-config, wayland-scanner and the headers for GTK 4, GStreamer, PipeWire, Wayland and xkbcommon.

```sh
make
build/osviz-viewer build/osviz-source demo
```

The demo runs on a single PC.

## License

[WTFPL](LICENSE)
