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

## Retina and UI scale

The window is drawn in screen pixels at the system's UI scale, so on a Retina
screen it is twice the size and sharp rather than tiny:

- The scale is the system font size over 12 pt: RenkuOS's UI scale 100%, 150%
  and 200% (12, 18 and 24 pt) draw it at 1x, 1.5x and 2x, rounded to half
  steps from 1 to 3.
- With R Retina's UI scale Automatic and the font still at 12 pt (a screen
  switched to after boot, say), it follows the screen's pixel density as
  app_server does (EDID size, dpi / 110): a Retina panel gets 2x. A 100%
  picked by hand stays 1x, and so does a system without R Retina whose font
  is 12 pt.
- `RWORLDSDR_SCALE=2` (or 1, 1.5, ...) overrides it, for testing.

Text, the VFD panel, the waterfall (a column per screen pixel) and the flags
(`data/flags@2x.bin`, 32 x 24) are drawn at screen resolution. The scale is
picked at start: after changing the UI scale, start the app again.

## Building

`tools/cross-build.sh x86_64|x86_gcc2|arm64` cross-compiles `dist/<arch>/` with
Docker (`X86_CONTEXT` names the docker context of the x86 images), and
`tools/make-hpkg.sh <arch>` attaches the resources and packages it as
`dist/rworldsdr-<version>-<arch>.hpkg` (`rworldsdr_x86` on x86_gcc2).
`./install.sh` installs a local build into `~/config/non-packaged` instead.

The window follows the web page: the same colours, the Doto and Geist fonts
(`fonts/`, installed with the package) and country flags (`data/flags.bin`,
`data/flags@2x.bin`). `tools/make-fonts.py` and `tools/make-flags.py`
regenerate them.

## Changes

- 1.2.2: stations near a band edge play on the right band. A shortwave or
  AM station within 90 kHz of a profile's edge (Alamogordo, Salto do Lontra,
  Bremen and 18 more receivers, 87 stations) found no profile and switched the
  receiver to its first band instead. A window now holds a station when the
  demodulator's passband fits: 90 kHz from the edge for FM, 5 kHz for AM and
  shortwave. A station no band holds gets "This receiver doesn't cover ... ·
  try another" and no band switch. One such station removed from the data.
- 1.2.1: smoother sound. The audio buffer adapts (0.6 s, up to 1.2 s after
  an underrun) and follows the sound card's clock by resampling within 0.5%,
  so a sound card that runs slightly fast or slow no longer drains or floods
  it; short fades instead of clicks. RWORLDSDR_AUDIO_LOG=1 prints buffer
  statistics. Under QEMU, RenkuOS arm64 with patch 0120 (48 kHz) removes the
  remaining dropouts of the emulated HDA device.
- 1.2.0-2: receiver data only. New profile ids for the receivers that had
  renamed their bands (Lorqui, Washington, Essen, Bradford, Beograd, Boecillo,
  Paderborn, Malaga FM, West Allis), so their stations play again; nine
  receivers that no longer answer removed; 105 receivers.
- 1.2.0: scales with the system's UI scale, 2x on a Retina screen (see above);
  sharp waterfall and flags at 2x. Unchanged at 100%.
  Switching an OpenWebRX receiver to another band no longer shows the old
  band's waterfall and scale; a switch the receiver ignores is retried once,
  then the status says so (some receivers have dropped their FM profile).
- 1.1.0: the window drawn like the web page.
