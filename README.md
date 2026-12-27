# <img src="docs/icon.png" width="44" height="44" align="absmiddle" alt=""> R WorldSDR

**English** | [한국어](README.ko.md)

Listen to FM, AM and shortwave broadcasts as they are received right now by
public WebSDR receivers around the world (OpenWebRX and KiwiSDR). Pick a station
and the app tunes that receiver for you: no account and no plug-in are needed.

- 202 receivers in 42 countries: 1,628 FM, 1,119 AM and 1,842 shortwave entries
- a station-radio display with a seven-segment dial, RDS name and text, and
  signal and L/R meters
- a live waterfall of the receiver's band, with station labels you can click
- search by station, genre, place or frequency; click a location to list only
  that receiver
- shortwave entries are listed only while they are on air (EiBi schedule, UTC)
- FM carriers without RDS show up as "*city* *frequency*MHz", so every station
  that can be heard is listed

![Web](docs/screenshots/web.png)

## Install

Everything is on the [Releases page](https://github.com/rainygirl/rworldsdr/releases/latest).

### Web (any desktop browser)

The web app is a single HTML file with the station data built in.

1. Download [`rworldsdr.html`](https://github.com/rainygirl/rworldsdr/releases/latest/download/rworldsdr.html).
2. Open it in Chrome, Safari, Firefox or Edge (double-click it, or drag it into a
   browser window).

There is no server and nothing to install. Open it as a local file or serve it
over plain `http://`: on an `https://` page, browsers block the `ws://`
connections that most receivers need.

### macOS

![macOS](docs/screenshots/macos.png)

A native window around the same page (WKWebView, no title bar). It needs macOS 13
or later on Apple silicon.

Quit R WorldSDR and run this in Terminal to install or update. New installs go to `~/Applications`.

```sh
curl -fsSL https://raw.githubusercontent.com/rainygirl/rworldsdr/main/app/update.sh | /bin/bash
```

1. Download [`R-WorldSDR-macOS.zip`](https://github.com/rainygirl/rworldsdr/releases/download/mac-1.2.3/R-WorldSDR-macOS.zip)
   and unzip it.
2. Move **R WorldSDR.app** to Applications.
3. The app is signed ad hoc, not notarized, so the first time macOS refuses to
   open it. Right-click it and choose **Open**, or run:

   ```sh
   xattr -dr com.apple.quarantine "/Applications/R WorldSDR.app"
   ```

To build it yourself instead, use the Xcode command line tools:
`git clone https://github.com/rainygirl/rworldsdr && cd rworldsdr && sh app/build.sh`.

### Windows

![Windows](docs/screenshots/windows.png)

The same page in a WinUI 3 window, shaped like the Mac app: no title bar, drag
the window by the strip above the panel or by the panel itself, double-click it
to maximize. Windows 10 (1809) or later, x64 or ARM64; it uses the Edge WebView2
runtime that Windows already has.

1. Download [`R-WorldSDR-Windows-x64.zip`](https://github.com/rainygirl/rworldsdr/releases/latest/download/R-WorldSDR-Windows-x64.zip)
   (or [`R-WorldSDR-Windows-arm64.zip`](https://github.com/rainygirl/rworldsdr/releases/latest/download/R-WorldSDR-Windows-arm64.zip)
   on ARM PCs) and extract it anywhere.
2. Run **RWorldSDR.exe** in the `R WorldSDR` folder. .NET and the Windows App SDK
   are included, so there is nothing else to install.
3. The app is not code-signed, so SmartScreen may say "Windows protected your PC"
   the first time: choose **More info**, then **Run anyway**.

To build it yourself: `dotnet publish win/RWorldSDR.csproj -c Release -r win-x64 -p:Platform=x64`
on Windows with the .NET 10 SDK (`.github/workflows/windows.yml` does this for both architectures).

### RenkuOS / Haiku

![RenkuOS](docs/screenshots/renkuos.png)

A native Be API application with the same panel, waterfall and station list, for
x86_64, arm64 and 32-bit x86 (x86_gcc2 hybrid). From 1.2.0 it follows the
system's UI scale (150%, 200%) and is drawn at twice the size, sharp, on a
Retina screen.

**From the package repository** (recommended: `pkgman update` keeps it current):

```sh
pkgman add-repo https://pkgman.rainygirl.com/$(getarch)   # once
pkgman install rworldsdr                                  # 32-bit x86: rworldsdr_x86
```

**From GitHub**: download the package for your system from the Releases page and
put it in `~/config/packages`; Haiku activates it right away. The package needs
OpenSSL, which a package from the repository brings in by itself; with a
downloaded file, install it first if it is missing (`pkgman install openssl3`, or
`openssl3_x86` on 32-bit x86).

| System (`getarch`) | Package |
| --- | --- |
| x86_64 | `rworldsdr-1.0.0-1-x86_64.hpkg` |
| arm64 | `rworldsdr-1.0.0-1-arm64.hpkg` |
| x86_gcc2 (32-bit) | `rworldsdr_x86-1.0.0-1-x86_gcc2.hpkg` |

```sh
cp rworldsdr-1.0.0-1-x86_64.hpkg ~/config/packages/
```

Start it from Deskbar: **Applications > R WorldSDR**. It is also listed in
R AppMarket. To build it from source, see [renkuos/README.md](renkuos/README.md).

## Project layout

| Path | What it is |
| --- | --- |
| `index.html` | the built web app (template and data in one file; released as `rworldsdr.html`) |
| `src/template.html` | the page source; `src/data/receivers.json` is the station data |
| `src/tools/` | receiver scans, the data build (`gen_new.py`, `add_unnamed.py`, `fmpeaks.py`) and the receiver check (`check_receivers.py`) |
| `app/` | the macOS app (`main.swift`, `build.sh`, icon) |
| `win/` | the Windows app (WinUI 3, C#) |
| `renkuos/` | the RenkuOS / Haiku app (C++, Be API) |

The raw scan results and downloaded source lists (`src/data/scan`, `src/data/dl`)
are not in the repository; the scan tools recreate them.

After a change to the template or the data, rebuild `index.html` with
`cd src/tools && python3 -c "import common; common.build()"`. Then run
`sh app/build.sh` for the Mac app, and `sh renkuos/tools/export-data.sh` for the
RenkuOS app. `node src/tools/fitcheck.js` then checks that every OpenWebRX
station lies on a band profile that holds it: 90 kHz inside the profile's edge
for FM, 5 kHz for AM and shortwave (the rule the page, the RenkuOS app and
`check_receivers.py` share).

Receivers change their band profiles and go away. `python3 src/tools/check_receivers.py`
visits each one briefly (no band switches) and lists those whose profile ids
changed, whose band is gone or that do not answer; with `--fix` it updates the
ids and drops the stations no profile covers any more. Removing a receiver that
stays down is left to hand.

## A note on the receivers

Every receiver is run by a volunteer and has a few slots. Do not hold one for
hours or open many at once, and respect a receiver that limits or blocks
anonymous users. The scan tools wait at least 25 s between band switches and
use one connection per receiver.

## License

MIT. See [LICENSE](LICENSE). The RenkuOS app ships the page's fonts, Doto and
Geist, under the SIL Open Font License 1.1 (`renkuos/fonts/`), and country flags
from the public-domain [region-flags](https://github.com/googlefonts/noto-emoji/tree/main/third_party/region-flags) set.
The Windows app shows flags with the [Twemoji Country Flags](https://github.com/talkjs/country-flag-emoji-polyfill)
font (MIT; Twemoji art CC-BY 4.0, `win/TwemojiCountryFlags-LICENSE.md`).
