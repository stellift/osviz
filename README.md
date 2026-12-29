<p align="center">
  <img src="assets/logo.png" alt="osviz" width="720">
</p>

<p align="center">
  Drag a window off one Linux PC and onto the screen of another.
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

Say the desktop under your desk runs the heavy stuff and the laptop has the nicer screen. osviz plugs that laptop into the desktop as a second monitor, through SSH. Whatever you drag there still runs on the desktop; you click, type and paste into it from the laptop. Copied images make the trip as well. Sound doesn't.

It's young. Expect rough edges.

## Install

Each PC gets one program.

| PC | Program |
| :-- | :-- |
| Runs the apps, accepts SSH | `osviz-source` |
| Shows the windows | `osviz-viewer` |

Grab the matching file from [releases](https://github.com/stellift/osviz/releases/latest), then:

```sh
sudo pacman -U ./osviz-*.pkg.tar.zst   # Arch
sudo dnf install ./osviz-*.rpm         # Fedora
sudo apt install ./osviz-*.deb         # Debian 13, Ubuntu 26.04
```

<details>
<summary>Some other distro</summary>
<br>

```sh
curl -fsSLO https://github.com/stellift/osviz/releases/latest/download/install.sh
sh install.sh source   # or viewer
```

It checks the download, copies the binary to `/usr/local/bin` and tells you which libraries are missing. `sh install.sh uninstall` undoes it.

</details>

You need glibc and an x86-64 processor with AVX2, which rules out most machines from before 2013.

## Use

From the PC with the good screen:

```sh
osviz-viewer ssh HOST osviz-source
```

A window opens. That's the new monitor. Over on `HOST`, push something past the edge of the screen and it lands there.

<kbd>F11</kbd> goes fullscreen. Closing the viewer unplugs the monitor, and `HOST` takes its windows back.

## Where it runs

The viewer only wants GTK 4. The source is pickier: Wayland, plus a compositor that can invent a monitor out of thin air.

| Source desktop | How | Tried? |
| :-- | :-- | :-- |
| Sway | wlroots protocols | Yes, headless |
| GNOME | desktop portal | Only against a fake portal |
| Hyprland | wlroots protocols | Not on a real session |
| KDE and the rest | desktop portal, if it offers virtual monitors | No |

The portal asks for permission the first time. If you run one of the untested ones, an [issue](https://github.com/stellift/osviz/issues) saying what happened would help a lot.

## Build

osviz is written in [Blood](https://github.com/anomalyco/blood) 0.0.22, with C where it touches the system. You'll also want Clang, pkg-config, wayland-scanner and the headers for GTK 4, GStreamer, PipeWire, Wayland and xkbcommon.

```sh
make
build/osviz-viewer build/osviz-source demo
```

The demo bounces a square around, no second PC required.

## License

[WTFPL](LICENSE). Do what the fuck you want to.
