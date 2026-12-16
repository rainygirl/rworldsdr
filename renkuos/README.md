# R WorldSDR for RenkuOS (Haiku)

Native Be API version of the R WorldSDR page and Mac app: FM, AM
and shortwave stations heard on public OpenWebRX and KiwiSDR receivers.
Click a station to listen; click a location to show only that receiver.

## Install

From the RENKU package repository (x86_64, arm64 and 32-bit x86):

```sh
pkgman add-repo https://pkgman.rainygirl.com/$(getarch)   # once
pkgman install rworldsdr        # rworldsdr_x86 on x86_gcc2
```

It appears in Deskbar's Applications menu as **R WorldSDR**.

## Building

`tools/cross-build.sh x86_64|x86_gcc2|arm64` cross-compiles `dist/<arch>/` with
Docker; the pkgman recipe `rworldsdr` attaches the resources and packages
it. `./install.sh` installs a local build into `~/config/non-packaged` instead.

The window follows the web page: the same colours, the Doto and Geist fonts
(`fonts/`, installed with the package) and country flags (`data/flags.bin`).
`tools/make-fonts.py` and `tools/make-flags.py` regenerate them.
