<p align="center">
  <img src="assets/logo.png" alt="osviz" width="420">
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

osviz adds your other PC as an extra monitor over SSH, so the windows you drag there keep running on the first PC while you use them with the mouse and keyboard of the second, and the clipboard works both ways, including images. It's still an early version, so there's no audio and you will probably run into bugs.

## Install

| PC | Program |
| :-- | :-- |
| Runs the apps, accepts SSH | `osviz-source` |
| Shows the windows | `osviz-viewer` |

Both PCs need to be x86-64 with glibc and AVX2, and the packages are on the [releases page](https://github.com/stellift/osviz/releases/latest), one for each PC:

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

The script installs to `/usr/local/bin` and lists any missing libraries, and `sh install.sh uninstall` removes everything.

</details>

## Use

On the PC that will show the windows:

```sh
osviz-viewer ssh HOST osviz-source
```

This opens a window with the new monitor in it, and from then on anything you drag past the edge of the screen on `HOST` shows up there. You can press <kbd>F11</kbd> for fullscreen, and when you close the viewer the monitor is removed and the windows go back to `HOST`.

## Where it runs

`osviz-viewer` runs on any desktop with GTK 4 and GStreamer, while `osviz-source` needs Wayland and one of these:

| Desktop | Uses | Tested |
| :-- | :-- | :-- |
| Sway | wlroots protocols | yes, headless only |
| GNOME | desktop portal | with a mock portal |
| Hyprland | wlroots protocols | not on a real session |
| KDE, others | desktop portal, if it offers virtual monitors | no |

On desktops that use the portal, the source PC asks for permission the first time you connect, and if you try osviz on KDE or Hyprland please [open an issue](https://github.com/stellift/osviz/issues) saying if it worked.

## Build

osviz is written in [Blood](https://github.com/anomalyco/blood) and C, and to build it you need Blood 0.0.22, Clang, pkg-config, wayland-scanner and the headers for GTK 4, GStreamer, PipeWire, Wayland and xkbcommon.

```sh
make
build/osviz-viewer build/osviz-source demo
```

The second command opens a demo that runs on a single PC.

## License

[WTFPL](LICENSE)
