<p align="center">
  <img src="assets/logo.png" alt="osviz" width="720">
</p>

<p align="center">
  Shove a window off the edge of one Linux PC. It turns up on the other.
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

Picture a loud tower in the corner with all the RAM, and a quiet laptop whose screen you actually like. With osviz the tower believes the laptop is a monitor. Compile over there, squint over here.

Nothing migrates. The process stays put on the tower; H.264 comes down an SSH pipe while clicks and keystrokes climb back up it. When nothing on screen moves, no video is sent. Copy a screenshot on either side and paste it on the other. Audio, for now, stays home with the tower.

Young software, sharp corners.

## Install

Two programs, one per PC. Don't swap them.

| PC | Program |
| :-- | :-- |
| Runs the apps, accepts SSH | `osviz-source` |
| Shows the windows | `osviz-viewer` |

Fetch yours from [releases](https://github.com/stellift/osviz/releases/latest) and hand it to the package manager:

```sh
sudo pacman -U ./osviz-*.pkg.tar.zst   # Arch
sudo dnf install ./osviz-*.rpm         # Fedora
sudo apt install ./osviz-*.deb         # Debian 13, Ubuntu 26.04
```

<details>
<summary>Void, Gentoo, something odder?</summary>
<br>

```sh
curl -fsSLO https://github.com/stellift/osviz/releases/latest/download/install.sh
sh install.sh source   # or viewer
```

Checksum first, then a copy into `/usr/local/bin`, then a grumble about whichever libraries you lack. Regrets? `sh install.sh uninstall`.

</details>

Musl won't do, and neither will a CPU without AVX2. Roughly: x86-64, Haswell or later.

## Use

Sit at the PC with the good screen and type:

```sh
osviz-viewer ssh HOST osviz-source
```

An empty desktop appears in a window. `HOST` thinks it just grew a monitor, so walk over and fling something past the edge.

<kbd>F11</kbd> fills the screen. Done? Close the viewer: the monitor evaporates and `HOST` gathers up its strays.

## Where it runs

The viewer gets by on GTK 4 and GStreamer. `osviz-source` is fussier: it needs Wayland and a compositor willing to conjure a monitor with no cable attached.

| Source desktop | How | Tried? |
| :-- | :-- | :-- |
| Sway | wlroots protocols | Yes, headless |
| GNOME | desktop portal | Only against a fake portal |
| Hyprland | wlroots protocols | Not on a real session |
| KDE and the rest | desktop portal, if it offers virtual monitors | No |

Portals ask permission once, on the source PC's own screen, so be near it. Got KDE or a real Hyprland box? Tell me [how it went](https://github.com/stellift/osviz/issues), especially if it blew up.

## Build

[Blood](https://github.com/anomalyco/blood) does the thinking (0.0.22 exactly) and a fair pile of C talks to the system libraries. Bring Clang, pkg-config, wayland-scanner, plus headers for GTK 4, GStreamer, PipeWire, Wayland and xkbcommon.

```sh
make
build/osviz-viewer build/osviz-source demo
```

That last line needs no second PC. You get an orange square, wandering.

## License

[WTFPL](LICENSE). Do what the fuck you want to.
